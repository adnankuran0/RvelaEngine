#include "editorpch.h"
#include "TerrainBrush.h"
#include "Commands/CommandHistory.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cmath>

namespace rv {

void TerrainBrush::PaintFoliage(TerrainAsset& asset,
                   const glm::vec3& centerLocal,
                   float localRadius,
                   float dt,
                   bool shiftDown, const BrushAlphaMask* mask)
{
    const uint32_t res = asset.GetGrassResolution();
    if (res == 0 || asset.GetGrassPrototypes().empty() || localRadius <= 1e-4f)
        return;

    const size_t protoIdx = std::min(static_cast<size_t>(std::max(0, GetToolState().selectedFolliageProto)),
                                     asset.GetGrassPrototypes().size() - 1);

    const BrushDabSampler sampler = MakeBrushDabSampler(localRadius, mask);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    auto& density = asset.GetGrassDensityMapMutable(protoIdx);
    const float desired = shiftDown ? 0.0f : GetToolState().folliageTargetDensity;

    for (uint32_t z = minZ; z <= maxZ; ++z)
    {
        float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = minX; x <= maxX; ++x)
        {
            float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            glm::vec2 p = asset.UVToLocalXZ(u, v);
            float w = sampler.Sample(p.x - centerLocal.x, p.y - centerLocal.z);
            if (w <= 0.0f)
                continue;

            size_t idx = static_cast<size_t>(z) * res + x;
            float cur = static_cast<float>(density[idx]) / 255.0f;
            float alpha = std::clamp(w * GetToolState().brushStrength * dt * 12.0f, 0.0f, 1.0f);
            float next = glm::mix(cur, desired, alpha);
            density[idx] = static_cast<uint8_t>(std::clamp(std::round(next * 255.0f), 0.0f, 255.0f));
        }
    }

    asset.MarkGrassDirty();
    GetActiveStroke().folliageRect.Expand(minX, minZ, maxX, maxZ);
}

void TerrainBrush::PlaceProps(TerrainAsset& asset,
                  const glm::vec3& centerLocal,
                  float localRadius,
                  bool shiftDown)
{
    if (asset.GetTreePrototypes().empty() || localRadius <= 1e-4f)
        return;

    const uint32_t protoIdx = static_cast<uint32_t>(std::clamp(
        GetToolState().selectedPropProto, 0, static_cast<int>(asset.GetTreePrototypes().size()) - 1));

    const auto& instances = asset.GetTreeInstances();
    auto& edits = GetActiveStroke().propEdits;
    const bool single = GetToolState().singleProp;

    auto visitNearby = [&](glm::vec2 center, float radius, auto visitor) {
        const auto lo = asset.LocalXZToUV(center.x - radius, center.y - radius);
        const auto hi = asset.LocalXZToUV(center.x + radius, center.y + radius);
        for (auto z = TerrainAsset::TreeCellAxis(lo.y); z <= TerrainAsset::TreeCellAxis(hi.y); ++z)
            for (auto x = TerrainAsset::TreeCellAxis(lo.x); x <= TerrainAsset::TreeCellAxis(hi.x); ++x)
                for (uint32_t index : asset.GetTreeCells()[z * TREE_GRID_SIDE + x].indices)
                {
                    const auto uv = instances[index].normalizedXZ;
                    const auto delta = asset.UVToLocalXZ(uv.x, uv.y) - center;
                    const float d2 = glm::dot(delta, delta);
                    if (d2 <= radius * radius && visitor(index, d2))
                        return true;
                }
        return false;
    };

    if (shiftDown)
    {
        std::vector<uint32_t> hits;
        float best = localRadius * localRadius;
        visitNearby(glm::vec2(centerLocal.x, centerLocal.z), localRadius, [&](uint32_t index, float d2) {
            if (!single)
                hits.push_back(index);
            else if (instances[index].prototypeIndex == protoIdx && d2 <= best)
            {
                best = d2;
                hits.assign(1, index);
            }
            return false;
        });
        std::sort(hits.rbegin(), hits.rend());
        for (uint32_t index : hits)
        {
            edits.push_back({ index, instances[index], false });
            asset.EraseTree(index);
        }
        return;
    }

    std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
    const float minSpacingSq = GetToolState().propMinSpacing * GetToolState().propMinSpacing;
    const int attempts = single ? 1 : std::max(1, GetToolState().propBrushDensity);

    for (int i = 0; i < attempts; ++i)
    {
        float r = single ? 0.0f : std::sqrt(unitDist(GetRng())) * localRadius;
        float angle = unitDist(GetRng()) * 6.28318530718f;
        glm::vec2 candidateXZ(centerLocal.x + std::cos(angle) * r,
                              centerLocal.z + std::sin(angle) * r);

        glm::vec2 uv = asset.LocalXZToUV(candidateXZ.x, candidateXZ.y);
        if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
            continue;
        if (asset.IsHoleAtUV(uv.x, uv.y))
            continue;

        if (!single && visitNearby(candidateXZ, GetToolState().propMinSpacing,
            [&](uint32_t, float d2) { return d2 < minSpacingSq; }))
            continue;

        TerrainTreeInstance inst;
        inst.normalizedXZ = uv;
        inst.prototypeIndex = protoIdx;
        inst.yawSample = unitDist(GetRng());
        inst.scaleSample = unitDist(GetRng());
        inst.orientationSample = { unitDist(GetRng()), unitDist(GetRng()) };
        inst.verticalOffset = 0.0f;

        edits.push_back({ instances.size(), inst, true });
        asset.InsertTree(instances.size(), inst);
    }
}

void TerrainBrush::FillFoliage(Scene& scene, TerrainAsset& asset, int selected)
{
    const uint32_t res = asset.GetGrassResolution();
    if (res > 0)
    {
        TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
        auto before = asset.GetGrassDensityMap(selected);
        auto& dst = asset.GetGrassDensityMapMutable(selected);
        uint8_t fillVal = static_cast<uint8_t>(std::clamp(std::round(TerrainBrush::GetToolState().folliageTargetDensity * 255.0f), 0.0f, 255.0f));
        std::fill(dst.begin(), dst.end(), fillVal);
        asset.MarkGrassDirty();

        CommandHistory::Get().Execute(std::make_unique<TerrainFolliageStrokeCommand>(
            asset.GetUUID(), static_cast<size_t>(selected), fullRect,
            std::move(before), dst, "Fill Folliage Prototype"));
        scene.SetDirty(true);
    }
}

void TerrainBrush::ClearProps(Scene& scene, TerrainAsset& asset, int selected)
{
    auto before = asset.GetTreeInstances();
    auto& instances = asset.GetTreeInstancesMutable();
    const uint32_t targetIdx = static_cast<uint32_t>(selected);
    instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
        return inst.prototypeIndex == targetIdx;
    }), instances.end());
    if (instances.size() != before.size())
    {
        asset.MarkTreesDirty();
        CommandHistory::Get().RecordApplied(std::make_unique<TerrainPropStrokeCommand>(
            asset.GetUUID(), std::move(before), instances, "Clear Prop Prototype Instances"));
        scene.SetDirty(true);
    }
}

void TerrainBrush::RandomizeProps(Scene& scene, TerrainAsset& asset, int selected)
{
    auto before = asset.GetTreeInstances();
    auto& instances = asset.GetTreeInstancesMutable();
    const uint32_t targetIdx = static_cast<uint32_t>(selected);
    std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
    bool anyUpdated = false;
    for (auto& inst : instances)
    {
        if (inst.prototypeIndex != targetIdx)
            continue;
        inst.yawSample = unitDist(TerrainBrush::GetRng());
        inst.scaleSample = unitDist(TerrainBrush::GetRng());
        inst.orientationSample = { unitDist(TerrainBrush::GetRng()), unitDist(TerrainBrush::GetRng()) };
        anyUpdated = true;
    }
    if (anyUpdated)
    {
        asset.MarkTreesDirty();
        CommandHistory::Get().RecordApplied(std::make_unique<TerrainPropStrokeCommand>(
            asset.GetUUID(), std::move(before), instances, "Re-randomize Placed Props"));
        scene.SetDirty(true);
    }
}

}
