#include "editorpch.h"
#include "TerrainFoliageTool.h"
#include "TerrainBrushController.h"
#include "InspectorUIUtils.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include "Asset/AssetManager.h"
#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace rv {
void TerrainFoliageTool::ApplyGrassDab(TerrainAsset& asset,
                   const glm::vec3& centerLocal,
                   float localRadius,
                   float dt,
                   bool shiftDown)
{
    const uint32_t res = asset.GetGrassResolution();
    if (res == 0 || asset.GetGrassPrototypes().empty() || localRadius <= 1e-4f)
        return;

    const size_t protoIdx = std::min(static_cast<size_t>(std::max(0, TerrainBrushController::GetToolState().selectedGrassProto)),
                                     asset.GetGrassPrototypes().size() - 1);

    const BrushDabSampler sampler = TerrainBrushController::MakeBrushDabSampler(localRadius);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    auto& density = asset.GetGrassDensityMapMutable(protoIdx);
    const float desired = shiftDown ? 0.0f : TerrainBrushController::GetToolState().grassTargetDensity;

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
            float alpha = std::clamp(w * TerrainBrushController::GetToolState().brushStrength * dt * 12.0f, 0.0f, 1.0f);
            float next = glm::mix(cur, desired, alpha);
            density[idx] = static_cast<uint8_t>(std::clamp(std::round(next * 255.0f), 0.0f, 255.0f));
        }
    }

    asset.MarkGrassDirty();
    TerrainBrushController::GetActiveStroke().grassRect.Expand(minX, minZ, maxX, maxZ);
}

void TerrainFoliageTool::ApplyTreeDab(TerrainAsset& asset,
                  const glm::vec3& centerLocal,
                  float localRadius,
                  bool shiftDown)
{
    if (asset.GetTreePrototypes().empty() || localRadius <= 1e-4f)
        return;

    const uint32_t protoIdx = static_cast<uint32_t>(std::clamp(
        TerrainBrushController::GetToolState().selectedTreeProto, 0, static_cast<int>(asset.GetTreePrototypes().size()) - 1));
    const auto& proto = asset.GetTreePrototypes()[protoIdx];

    auto& instances = asset.GetTreeInstancesMutable();
    const float radiusSq = localRadius * localRadius;

    if (shiftDown)
    {
        size_t beforeCount = instances.size();
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            glm::vec2 instXZ = asset.UVToLocalXZ(inst.normalizedXZ.x, inst.normalizedXZ.y);
            glm::vec2 d = instXZ - glm::vec2(centerLocal.x, centerLocal.z);
            return glm::dot(d, d) <= radiusSq;
        }), instances.end());

        if (instances.size() != beforeCount)
        {
            asset.MarkTreesDirty();
            TerrainBrushController::GetActiveStroke().treesModified = true;
        }
        return;
    }

    std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
    const float minSpacingSq = TerrainBrushController::GetToolState().treeMinSpacing * TerrainBrushController::GetToolState().treeMinSpacing;
    const int attempts = std::max(1, TerrainBrushController::GetToolState().treeBrushDensity);
    bool addedAny = false;

    for (int i = 0; i < attempts; ++i)
    {
        float r = std::sqrt(unitDist(TerrainBrushController::GetRng())) * localRadius;
        float angle = unitDist(TerrainBrushController::GetRng()) * 6.28318530718f;
        glm::vec2 candidateXZ(centerLocal.x + std::cos(angle) * r,
                              centerLocal.z + std::sin(angle) * r);

        glm::vec2 uv = asset.LocalXZToUV(candidateXZ.x, candidateXZ.y);
        if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
            continue;
        if (asset.IsHoleAtUV(uv.x, uv.y))
            continue;

        bool tooClose = false;
        for (const auto& existing : instances)
        {
            glm::vec2 exXZ = asset.UVToLocalXZ(existing.normalizedXZ.x, existing.normalizedXZ.y);
            glm::vec2 diff = exXZ - candidateXZ;
            if (glm::dot(diff, diff) < minSpacingSq)
            {
                tooClose = true;
                break;
            }
        }
        if (tooClose)
            continue;

        TerrainTreeInstance inst;
        inst.normalizedXZ = uv;
        inst.prototypeIndex = protoIdx;
        const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
        inst.rotationY = (rotRand > 0.001f) ? (unitDist(TerrainBrushController::GetRng()) * 6.28318530718f * rotRand) : 0.0f;
        const float minS = std::min(proto.minScale, proto.maxScale);
        const float maxS = std::max(proto.minScale, proto.maxScale);
        const float midS = 0.5f * (minS + maxS);
        const float sampledS = glm::mix(minS, maxS, unitDist(TerrainBrushController::GetRng()));
        inst.scale = glm::mix(midS, sampledS, std::clamp(proto.scaleRandomness, 0.0f, 1.0f));
        inst.verticalOffset = 0.0f;

        instances.push_back(inst);
        addedAny = true;
    }

    if (addedAny)
    {
        asset.MarkTreesDirty();
        TerrainBrushController::GetActiveStroke().treesModified = true;
    }
}

void AutoPopulateGrass(Scene& scene, TerrainAsset& asset, size_t protoIdx)
{
    const uint32_t res = asset.GetGrassResolution();
    if (res == 0 || protoIdx >= asset.GetGrassPrototypes().size())
        return;

    const float minH = std::min(TerrainBrushController::GetToolState().autoGrassMinHeight, TerrainBrushController::GetToolState().autoGrassMaxHeight);
    const float maxH = std::max(TerrainBrushController::GetToolState().autoGrassMinHeight, TerrainBrushController::GetToolState().autoGrassMaxHeight);
    const float minSlope = std::min(TerrainBrushController::GetToolState().autoGrassMinSlope, TerrainBrushController::GetToolState().autoGrassMaxSlope);
    const float maxSlope = std::max(TerrainBrushController::GetToolState().autoGrassMinSlope, TerrainBrushController::GetToolState().autoGrassMaxSlope);
    const int layerFilter = TerrainBrushController::GetToolState().autoGrassLayerFilter;
    const float minLayerWeight = std::clamp(TerrainBrushController::GetToolState().autoGrassMinLayerWeight, 0.0f, 1.0f);
    const float targetDensity = std::clamp(TerrainBrushController::GetToolState().autoGrassDensity, 0.0f, 1.0f);
    const float noiseStrength = std::clamp(TerrainBrushController::GetToolState().autoGrassNoiseStrength, 0.0f, 1.0f);
    const float maxTerrainH = asset.GetMaxHeight();

    auto before = asset.GetGrassDensityMap(protoIdx);
    auto& dst = asset.GetGrassDensityMapMutable(protoIdx);
    if (dst.size() != static_cast<size_t>(res) * res)
        return;

    for (uint32_t z = 0; z < res; ++z)
    {
        const float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = 0; x < res; ++x)
        {
            const float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            const size_t idx = static_cast<size_t>(z) * res + x;
            const float prev = static_cast<float>(dst[idx]) / 255.0f;

            float density = 0.0f;
            if (!asset.IsHoleAtUV(u, v))
            {
                const float worldY = asset.SampleNormalizedHeight(u, v) * maxTerrainH;
                if (worldY >= minH && worldY <= maxH)
                {
                    const glm::vec2 localXZ = asset.UVToLocalXZ(u, v);
                    const glm::vec3 n = asset.GetLocalNormalAt(localXZ.x, localXZ.y);
                    const float slopeDeg = glm::degrees(std::acos(std::clamp(n.y, -1.0f, 1.0f)));
                    if (slopeDeg >= minSlope && slopeDeg <= maxSlope)
                    {
                        float layerFactor = 1.0f;
                        if (layerFilter >= 0)
                        {
                            const float w = asset.SampleLayerWeightAtUV(u, v, layerFilter);
                            layerFactor = (w >= minLayerWeight) ? w : 0.0f;
                        }

                        if (layerFactor > 0.0f)
                        {
                            float noiseFactor = 1.0f;
                            if (noiseStrength > 0.001f)
                            {
                                const float fbm = 0.5f + 0.5f * TerrainBrushController::FBMNoise2D(localXZ.x * 0.05f, localXZ.y * 0.05f, static_cast<int>(protoIdx * 97 + 13));
                                noiseFactor = glm::mix(1.0f, std::clamp(fbm * 1.25f, 0.0f, 1.0f), noiseStrength);
                            }
                            density = std::clamp(targetDensity * layerFactor * noiseFactor, 0.0f, 1.0f);
                        }
                    }
                }
            }

            const float outVal = TerrainBrushController::GetToolState().autoGrassClearExisting ? density : std::max(prev, density);
            dst[idx] = static_cast<uint8_t>(std::clamp(std::round(outVal * 255.0f), 0.0f, 255.0f));
        }
    }

    if (dst != before)
    {
        TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
        asset.MarkGrassDirty();
        CommandHistory::Get().Execute(std::make_unique<TerrainGrassStrokeCommand>(
            asset.GetUUID(), protoIdx, fullRect,
            std::move(before), dst, "Auto Populate Grass"));
        scene.SetDirty(true);
    }
}

void AutoPopulateProps(Scene& scene, TerrainAsset& asset, uint32_t protoIdx)
{
    const auto& protos = asset.GetTreePrototypes();
    if (protoIdx >= protos.size())
        return;

    const auto& proto = protos[protoIdx];
    const float worldW = asset.GetWorldWidth();
    const float worldL = asset.GetWorldLength();
    const float maxTerrainH = asset.GetMaxHeight();
    if (worldW <= 1e-3f || worldL <= 1e-3f)
        return;

    const float minH = std::min(TerrainBrushController::GetToolState().autoPropMinHeight, TerrainBrushController::GetToolState().autoPropMaxHeight);
    const float maxH = std::max(TerrainBrushController::GetToolState().autoPropMinHeight, TerrainBrushController::GetToolState().autoPropMaxHeight);
    const float minSlope = std::min(TerrainBrushController::GetToolState().autoPropMinSlope, TerrainBrushController::GetToolState().autoPropMaxSlope);
    const float maxSlope = std::max(TerrainBrushController::GetToolState().autoPropMinSlope, TerrainBrushController::GetToolState().autoPropMaxSlope);
    const int layerFilter = TerrainBrushController::GetToolState().autoPropLayerFilter;
    const float minLayerWeight = std::clamp(TerrainBrushController::GetToolState().autoPropMinLayerWeight, 0.0f, 1.0f);
    const float minSpacing = std::max(0.25f, TerrainBrushController::GetToolState().autoPropMinSpacing);
    const float minSpacingSq = minSpacing * minSpacing;
    const int targetCount = std::max(1, TerrainBrushController::GetToolState().autoPropCount);

    auto before = asset.GetTreeInstances();
    auto& instances = asset.GetTreeInstancesMutable();

    if (TerrainBrushController::GetToolState().autoPropClearExisting)
    {
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            return inst.prototypeIndex == protoIdx;
        }), instances.end());
    }

    const float cellSize = minSpacing;
    auto MakeCellKey = [](int cx, int cz) -> uint64_t {
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
    };

    std::unordered_map<uint64_t, std::vector<glm::vec2>> spatialGrid;
    spatialGrid.reserve(instances.size() + static_cast<size_t>(targetCount));
    for (const auto& ex : instances)
    {
        const glm::vec2 exXZ = asset.UVToLocalXZ(ex.normalizedXZ.x, ex.normalizedXZ.y);
        const int cx = static_cast<int>(std::floor(exXZ.x / cellSize));
        const int cz = static_cast<int>(std::floor(exXZ.y / cellSize));
        spatialGrid[MakeCellKey(cx, cz)].push_back(exXZ);
    }

    std::mt19937 rng(static_cast<uint32_t>(TerrainBrushController::GetToolState().autoPropSeed) + protoIdx * 9973u);
    std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);

    const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
    const float minS = std::min(proto.minScale, proto.maxScale);
    const float maxS = std::max(proto.minScale, proto.maxScale);
    const float midS = 0.5f * (minS + maxS);
    const float scaleRand = std::clamp(proto.scaleRandomness, 0.0f, 1.0f);

    const int maxAttempts = std::min(targetCount * 16, 200000);
    int placed = 0;

    for (int attempt = 0; attempt < maxAttempts && placed < targetCount; ++attempt)
    {
        const float u = unitDist(rng);
        const float v = unitDist(rng);
        if (asset.IsHoleAtUV(u, v))
            continue;

        const float worldY = asset.SampleNormalizedHeight(u, v) * maxTerrainH;
        if (worldY < minH || worldY > maxH)
            continue;

        const glm::vec2 candidateXZ = asset.UVToLocalXZ(u, v);
        const glm::vec3 n = asset.GetLocalNormalAt(candidateXZ.x, candidateXZ.y);
        const float slopeDeg = glm::degrees(std::acos(std::clamp(n.y, -1.0f, 1.0f)));
        if (slopeDeg < minSlope || slopeDeg > maxSlope)
            continue;

        if (layerFilter >= 0 && asset.SampleLayerWeightAtUV(u, v, layerFilter) < minLayerWeight)
            continue;

        const int cx = static_cast<int>(std::floor(candidateXZ.x / cellSize));
        const int cz = static_cast<int>(std::floor(candidateXZ.y / cellSize));
        bool tooClose = false;
        for (int dz = -1; dz <= 1 && !tooClose; ++dz)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                auto it = spatialGrid.find(MakeCellKey(cx + dx, cz + dz));
                if (it == spatialGrid.end())
                    continue;
                for (const glm::vec2& p : it->second)
                {
                    const glm::vec2 d = p - candidateXZ;
                    if (glm::dot(d, d) < minSpacingSq)
                    {
                        tooClose = true;
                        break;
                    }
                }
                if (tooClose)
                    break;
            }
        }
        if (tooClose)
            continue;

        TerrainTreeInstance inst;
        inst.normalizedXZ = glm::vec2(u, v);
        inst.prototypeIndex = protoIdx;
        inst.rotationY = (rotRand > 0.001f) ? (unitDist(rng) * 6.28318530718f * rotRand) : 0.0f;
        const float sampledS = glm::mix(minS, maxS, unitDist(rng));
        inst.scale = glm::mix(midS, sampledS, scaleRand);
        inst.verticalOffset = 0.0f;

        instances.push_back(inst);
        spatialGrid[MakeCellKey(cx, cz)].push_back(candidateXZ);
        ++placed;
    }

    if (placed > 0 || TerrainBrushController::GetToolState().autoPropClearExisting)
    {
        asset.MarkTreesDirty();
        CommandHistory::Get().Execute(std::make_unique<TerrainTreeStrokeCommand>(
            asset.GetUUID(), std::move(before), instances, "Auto Populate Props"));
        scene.SetDirty(true);
    }
}


void DrawLayerFilterCombo(const char* id, const TerrainAsset& asset, int& ioLayer)
{
    std::string currentLabel = (ioLayer < 0)
        ? "All Layers"
        : (std::to_string(ioLayer) + ": " + asset.GetLayer(static_cast<size_t>(ioLayer)).name);
    if (ImGui::BeginCombo(id, currentLabel.c_str()))
    {
        if (ImGui::Selectable("All Layers", ioLayer < 0))
            ioLayer = -1;
        for (int li = 0; li < static_cast<int>(MAX_TERRAIN_LAYERS); ++li)
        {
            const auto& l = asset.GetLayer(static_cast<size_t>(li));
            std::string opt = std::to_string(li) + ": " + l.name + (l.enabled ? "" : " (Disabled)");
            if (ImGui::Selectable(opt.c_str(), ioLayer == li))
                ioLayer = li;
        }
        ImGui::EndCombo();
    }
}

void TerrainFoliageTool::DrawGrassTab(Scene& scene, TerrainAsset& asset)
{
    ImGui::Spacing();
    TerrainBrushController::DrawCommonBrushSliders();

    if (UI::BeginPropertyTable("GrassBrushExtra"))
    {
        UI::PropertyLabel("Target Density");
        ImGui::SliderFloat("##GrassTargetD", &TerrainBrushController::GetToolState().grassTargetDensity, 0.0f, 1.0f, "%.2f");
        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();

    const auto& protos = asset.GetGrassPrototypes();
    if (ImGui::Button("+ Add Grass Prototype", ImVec2(-FLT_MIN, 24.0f)))
    {
        if (protos.size() < MAX_TERRAIN_GRASS_PROTOTYPES)
        {
            TerrainGrassPrototype proto;
            proto.name = "Grass " + std::to_string(protos.size());
            TerrainBrushController::GetToolState().selectedGrassProto = static_cast<int>(asset.AddGrassPrototype(proto));
            scene.SetDirty(true);
        }
    }

    if (protos.empty())
    {
        ImGui::TextDisabled("No grass prototypes added yet.");
        return;
    }

    for (int i = 0; i < static_cast<int>(protos.size()); ++i)
    {
        ImGui::PushID(i);
        bool selected = (TerrainBrushController::GetToolState().selectedGrassProto == i);
        std::string label = std::to_string(i) + ": " + protos[i].name;
        if (ImGui::Selectable(label.c_str(), selected))
            TerrainBrushController::GetToolState().selectedGrassProto = i;
        ImGui::PopID();
    }

    TerrainBrushController::GetToolState().selectedGrassProto = std::clamp(TerrainBrushController::GetToolState().selectedGrassProto, 0, static_cast<int>(protos.size()) - 1);
    TerrainGrassPrototype& proto = asset.GetGrassPrototypeMutable(TerrainBrushController::GetToolState().selectedGrassProto);

    ImGui::Spacing();
    float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
    if (ImGui::Button("Fill Prototype", ImVec2(halfW, 22.0f)))
    {
        const uint32_t res = asset.GetGrassResolution();
        if (res > 0)
        {
            TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
            auto before = asset.GetGrassDensityMap(TerrainBrushController::GetToolState().selectedGrassProto);
            auto& dst = asset.GetGrassDensityMapMutable(TerrainBrushController::GetToolState().selectedGrassProto);
            uint8_t fillVal = static_cast<uint8_t>(std::clamp(std::round(TerrainBrushController::GetToolState().grassTargetDensity * 255.0f), 0.0f, 255.0f));
            std::fill(dst.begin(), dst.end(), fillVal);
            asset.MarkGrassDirty();

            CommandHistory::Get().Execute(std::make_unique<TerrainGrassStrokeCommand>(
                asset.GetUUID(), static_cast<size_t>(TerrainBrushController::GetToolState().selectedGrassProto), fullRect,
                std::move(before), dst, "Fill Grass Prototype"));
            scene.SetDirty(true);
        }
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button("Remove Prototype", ImVec2(halfW, 22.0f)))
    {
        asset.RemoveGrassPrototype(static_cast<size_t>(TerrainBrushController::GetToolState().selectedGrassProto));
        TerrainBrushController::GetToolState().selectedGrassProto = std::max(0, TerrainBrushController::GetToolState().selectedGrassProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    ImGui::Spacing();
    ImGui::PushID(TerrainBrushController::GetToolState().selectedGrassProto + 500);
    bool changed = false;
    if (UI::BeginPropertyTable("GrassProtoProps"))
    {
        UI::PropertyLabel("Name");
        char nameBuf[64]{};
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", proto.name.c_str());
        if (ImGui::InputText("##GrassName", nameBuf, sizeof(nameBuf)))
        {
            proto.name = nameBuf;
            changed = true;
        }

        UI::PropertyLabel("Custom Clump Mesh");
        changed |= TerrainBrushController::DrawAssetDropField("GrassMesh", proto.meshUUID, "Built-in Crossed Blades", TerrainBrushController::IsMeshAssetPath);

        UI::PropertyLabel("Albedo Texture");
        changed |= TerrainBrushController::DrawAssetDropField("GrassTex", proto.albedoTextureUUID, "Drop Grass Albedo Texture", TerrainBrushController::IsTextureAssetPath);

        UI::PropertyLabel("Custom Material / Shader");
        changed |= TerrainBrushController::DrawAssetDropField("GrassMat", proto.materialUUID, "Built-in Grass Shader", TerrainBrushController::IsMaterialAssetPath);

        if (proto.albedoTextureUUID.IsValid())
        {
            UI::PropertyLabel("Color Tint Strength");
            changed |= ImGui::SliderFloat("##GrassAlbedoTint", &proto.albedoTintStrength, 0.0f, 1.0f, "%.2f");
        }

        UI::PropertyLabel("Base Color");
        changed |= ImGui::ColorEdit4("##BaseCol", &proto.baseColor.x);

        UI::PropertyLabel("Tip Color");
        changed |= ImGui::ColorEdit4("##TipCol", &proto.tipColor.x);

        UI::PropertyLabel("Dry / Variation Color");
        changed |= ImGui::ColorEdit4("##DryCol", &proto.dryColor.x);

        UI::PropertyLabel("Width Range (m)");
        changed |= ImGui::DragFloatRange2("##WidthRange", &proto.minWidth, &proto.maxWidth, 0.02f, 0.05f, 10.0f, "%.2f", "%.2f");

        UI::PropertyLabel("Height Range (m)");
        changed |= ImGui::DragFloatRange2("##HeightRange", &proto.minHeight, &proto.maxHeight, 0.02f, 0.05f, 10.0f, "%.2f", "%.2f");

        UI::PropertyLabel("Position Jitter");
        changed |= ImGui::SliderFloat("##GrassJitter", &proto.positionJitter, 0.0f, 1.5f, "%.2f");

        UI::PropertyLabel("Rotation Randomness");
        changed |= ImGui::SliderFloat("##GrassRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Tilt Randomness");
        changed |= ImGui::SliderFloat("##GrassTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Color Randomness");
        changed |= ImGui::SliderFloat("##GrassColRand", &proto.colorRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Translucency");
        changed |= ImGui::SliderFloat("##GrassTranslucency", &proto.translucency, 0.0f, 1.5f, "%.2f");

        UI::PropertyLabel("Density (per m2)");
        changed |= ImGui::SliderFloat("##GrassDensityMult", &proto.densityMultiplier, 0.1f, 12.0f, "%.2f");

        UI::PropertyLabel("Max Distance");
        changed |= ImGui::SliderFloat("##GrassMaxDist", &proto.maxDistance, 10.0f, 400.0f, "%.0f m");

        UI::PropertyLabel("Fade Range");
        changed |= ImGui::SliderFloat("##GrassFade", &proto.fadeRange, 1.0f, 100.0f, "%.1f m");

        UI::PropertyLabel("Wind Strength");
        changed |= ImGui::SliderFloat("##GrassWindStr", &proto.windStrength, 0.0f, 2.5f, "%.2f");

        UI::PropertyLabel("Wind Speed");
        changed |= ImGui::SliderFloat("##GrassWindSpd", &proto.windSpeed, 0.0f, 8.0f, "%.2f");

        UI::PropertyLabel("Alpha Cutoff");
        changed |= ImGui::SliderFloat("##GrassCutoff", &proto.alphaCutoff, 0.01f, 0.95f, "%.2f");

        UI::PropertyLabel("Slope Range (deg)");
        changed |= ImGui::DragFloatRange2("##GrassSlope", &proto.minSlopeDeg, &proto.maxSlopeDeg, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

        UI::PropertyLabel("Align To Normal");
        changed |= ImGui::Checkbox("##GrassAlign", &proto.alignToNormal);

        UI::PropertyLabel("Cast Shadows");
        changed |= ImGui::Checkbox("##GrassShadow", &proto.castShadows);

        UI::EndPropertyTable();
    }
    ImGui::PopID();

    if (changed)
    {
        asset.RebuildDependencies();
        asset.MarkGrassDirty();
        scene.SetDirty(true);
    }

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Auto Populate Grass"))
    {
        const float maxTerrainH = std::max(1.0f, asset.GetMaxHeight());
        TerrainBrushController::GetToolState().autoGrassMaxHeight = std::min(TerrainBrushController::GetToolState().autoGrassMaxHeight, maxTerrainH);
        TerrainBrushController::GetToolState().autoGrassMinHeight = std::clamp(TerrainBrushController::GetToolState().autoGrassMinHeight, 0.0f, maxTerrainH);

        if (UI::BeginPropertyTable("AutoGrassTable"))
        {
            UI::PropertyLabel("Height Range (m)");
            ImGui::DragFloatRange2("##AutoGrassH", &TerrainBrushController::GetToolState().autoGrassMinHeight, &TerrainBrushController::GetToolState().autoGrassMaxHeight, 0.25f, 0.0f, maxTerrainH, "%.1f", "%.1f");

            UI::PropertyLabel("Slope Range (deg)");
            ImGui::DragFloatRange2("##AutoGrassSlope", &TerrainBrushController::GetToolState().autoGrassMinSlope, &TerrainBrushController::GetToolState().autoGrassMaxSlope, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

            UI::PropertyLabel("Filter By Layer");
            DrawLayerFilterCombo("##AutoGrassLayer", asset, TerrainBrushController::GetToolState().autoGrassLayerFilter);

            if (TerrainBrushController::GetToolState().autoGrassLayerFilter >= 0)
            {
                UI::PropertyLabel("Min Layer Weight");
                ImGui::SliderFloat("##AutoGrassLayerW", &TerrainBrushController::GetToolState().autoGrassMinLayerWeight, 0.0f, 1.0f, "%.2f");
            }

            UI::PropertyLabel("Density");
            ImGui::SliderFloat("##AutoGrassDensity", &TerrainBrushController::GetToolState().autoGrassDensity, 0.05f, 1.0f, "%.2f");

            UI::PropertyLabel("Patch Noise");
            ImGui::SliderFloat("##AutoGrassNoise", &TerrainBrushController::GetToolState().autoGrassNoiseStrength, 0.0f, 1.0f, "%.2f");

            UI::PropertyLabel("Clear Existing");
            ImGui::Checkbox("##AutoGrassClear", &TerrainBrushController::GetToolState().autoGrassClearExisting);

            UI::EndPropertyTable();
        }

        if (ImGui::Button("Generate Grass", ImVec2(-FLT_MIN, 24.0f)))
            AutoPopulateGrass(scene, asset, static_cast<size_t>(TerrainBrushController::GetToolState().selectedGrassProto));
    }
}

void TerrainFoliageTool::DrawTreesTab(Scene& scene, TerrainAsset& asset)
{
    ImGui::Spacing();
    if (UI::BeginPropertyTable("TreeBrushTable"))
    {
        UI::PropertyLabel("Brush Radius");
        ImGui::SliderFloat("##TreeBrushRadius", &TerrainBrushController::GetToolState().brushRadius, 0.5f, 150.0f, "%.1f m");

        UI::PropertyLabel("Instances");
        ImGui::SliderInt("##TreeBrushCount", &TerrainBrushController::GetToolState().treeBrushDensity, 1, 25);

        UI::PropertyLabel("Min Spacing");
        ImGui::SliderFloat("##TreeSpacing", &TerrainBrushController::GetToolState().treeMinSpacing, 0.2f, 30.0f, "%.1f m");
        UI::EndPropertyTable();
    }
    ImGui::TextDisabled("Hold Shift + Drag to erase prop instances inside brush.");

    ImGui::Spacing();
    ImGui::Separator();

    auto& protos = asset.GetTreePrototypesMutable();
    if (ImGui::Button("+ Add Prop Prototype", ImVec2(-FLT_MIN, 24.0f)))
    {
        if (protos.size() < MAX_TERRAIN_TREE_PROTOTYPES)
        {
            TerrainTreePrototype proto;
            proto.name = "Prop " + std::to_string(protos.size());
            TerrainBrushController::GetToolState().selectedTreeProto = static_cast<int>(asset.AddTreePrototype(proto));
            scene.SetDirty(true);
        }
    }

    ImGui::TextDisabled("Total Placed Props: %zu", asset.GetTreeInstances().size());

    if (protos.empty())
    {
        ImGui::TextDisabled("No prop prototypes added yet.");
        return;
    }

    for (int i = 0; i < static_cast<int>(protos.size()); ++i)
    {
        ImGui::PushID(i);
        bool selected = (TerrainBrushController::GetToolState().selectedTreeProto == i);
        std::string label = std::to_string(i) + ": " + protos[i].name;
        if (ImGui::Selectable(label.c_str(), selected))
            TerrainBrushController::GetToolState().selectedTreeProto = i;
        ImGui::PopID();
    }

    TerrainBrushController::GetToolState().selectedTreeProto = std::clamp(TerrainBrushController::GetToolState().selectedTreeProto, 0, static_cast<int>(protos.size()) - 1);
    TerrainTreePrototype& proto = protos[TerrainBrushController::GetToolState().selectedTreeProto];

    ImGui::Spacing();
    float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
    if (ImGui::Button("Clear Prototype Instances", ImVec2(halfW, 22.0f)))
    {
        auto before = asset.GetTreeInstances();
        auto& instances = asset.GetTreeInstancesMutable();
        const uint32_t targetIdx = static_cast<uint32_t>(TerrainBrushController::GetToolState().selectedTreeProto);
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            return inst.prototypeIndex == targetIdx;
        }), instances.end());
        if (instances.size() != before.size())
        {
            asset.MarkTreesDirty();
            CommandHistory::Get().Execute(std::make_unique<TerrainTreeStrokeCommand>(
                asset.GetUUID(), std::move(before), instances, "Clear Prop Prototype Instances"));
            scene.SetDirty(true);
        }
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button("Remove Prototype", ImVec2(halfW, 22.0f)))
    {
        asset.RemoveTreePrototype(static_cast<size_t>(TerrainBrushController::GetToolState().selectedTreeProto));
        TerrainBrushController::GetToolState().selectedTreeProto = std::max(0, TerrainBrushController::GetToolState().selectedTreeProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    if (ImGui::Button("Rerandomize Placed Props", ImVec2(-FLT_MIN, 22.0f)))
    {
        auto before = asset.GetTreeInstances();
        auto& instances = asset.GetTreeInstancesMutable();
        const uint32_t targetIdx = static_cast<uint32_t>(TerrainBrushController::GetToolState().selectedTreeProto);
        std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
        const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
        const float minS = std::min(proto.minScale, proto.maxScale);
        const float maxS = std::max(proto.minScale, proto.maxScale);
        const float midS = 0.5f * (minS + maxS);
        const float scaleRand = std::clamp(proto.scaleRandomness, 0.0f, 1.0f);

        bool anyUpdated = false;
        for (auto& inst : instances)
        {
            if (inst.prototypeIndex != targetIdx)
                continue;
            inst.rotationY = (rotRand > 0.001f) ? (unitDist(TerrainBrushController::GetRng()) * 6.28318530718f * rotRand) : 0.0f;
            const float sampledS = glm::mix(minS, maxS, unitDist(TerrainBrushController::GetRng()));
            inst.scale = glm::mix(midS, sampledS, scaleRand);
            anyUpdated = true;
        }
        if (anyUpdated)
        {
            asset.MarkTreesDirty();
            CommandHistory::Get().Execute(std::make_unique<TerrainTreeStrokeCommand>(
                asset.GetUUID(), std::move(before), instances, "Re-randomize Placed Props"));
            scene.SetDirty(true);
        }
    }

    ImGui::Spacing();
    ImGui::PushID(TerrainBrushController::GetToolState().selectedTreeProto + 900);
    bool changed = false;
    if (UI::BeginPropertyTable("TreeProtoProps"))
    {
        UI::PropertyLabel("Name");
        char nameBuf[64]{};
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", proto.name.c_str());
        if (ImGui::InputText("##TreeName", nameBuf, sizeof(nameBuf)))
        {
            proto.name = nameBuf;
            changed = true;
        }

        UI::PropertyLabel("Prefab (.rprefab)");
        changed |= TerrainBrushController::DrawAssetDropFieldCustom("TreePrefab", proto.prefabUUID, "Drop Prefab or Model", TerrainBrushController::ResolvePrefabDropUUID);

        UI::PropertyLabel("Single Mesh");
        changed |= TerrainBrushController::DrawAssetDropField("TreeMesh", proto.meshUUID, proto.prefabUUID.IsValid() ? "Using Prefab" : "Drop Mesh Asset", TerrainBrushController::IsMeshAssetPath);

        UI::PropertyLabel("Material Override");
        changed |= TerrainBrushController::DrawAssetDropField("TreeMat", proto.materialUUID, proto.prefabUUID.IsValid() ? "Prefab Materials" : "Mesh Default Material", TerrainBrushController::IsMaterialAssetPath);

        UI::PropertyLabel("Scale Range");
        changed |= ImGui::DragFloatRange2("##TreeScale", &proto.minScale, &proto.maxScale, 0.02f, 0.05f, 20.0f, "%.2f", "%.2f");

        UI::PropertyLabel("Scale Randomness");
        changed |= ImGui::SliderFloat("##PropScaleRand", &proto.scaleRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Rotation Randomness");
        if (ImGui::SliderFloat("##PropRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f"))
        {
            proto.randomYaw = (proto.rotationRandomness > 0.001f);
            changed = true;
        }

        UI::PropertyLabel("Tilt Randomness");
        changed |= ImGui::SliderFloat("##PropTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Max Cull Distance");
        changed |= ImGui::SliderFloat("##TreeDist", &proto.maxDistance, 20.0f, 2500.0f, "%.0f m");

        UI::PropertyLabel("Align To Slope");
        changed |= ImGui::Checkbox("##TreeAlign", &proto.alignToNormal);

        UI::PropertyLabel("Cast Shadows");
        changed |= ImGui::Checkbox("##TreeShadow", &proto.castShadows);

        static const char* kColliderModes[] = { "None", "Capsule", "Prefab Colliders" };
        int colModeIdx = std::clamp(static_cast<int>(proto.colliderMode), 0, 2);
        UI::PropertyLabel("Collider Mode");
        if (ImGui::Combo("##TreeColMode", &colModeIdx, kColliderModes, IM_ARRAYSIZE(kColliderModes)))
        {
            proto.colliderMode = static_cast<TerrainTreeColliderMode>(colModeIdx);
            proto.hasCollider = (proto.colliderMode != TerrainTreeColliderMode::None);
            changed = true;
        }

        if (proto.colliderMode == TerrainTreeColliderMode::Capsule)
        {
            UI::PropertyLabel("Collider Radius");
            changed |= ImGui::DragFloat("##TreeColRad", &proto.colliderRadius, 0.02f, 0.05f, 20.0f, "%.2f m");

            UI::PropertyLabel("Collider Half Height");
            changed |= ImGui::DragFloat("##TreeColHH", &proto.colliderHalfHeight, 0.05f, 0.05f, 50.0f, "%.2f m");

            UI::PropertyLabel("Collider Offset");
            changed |= ImGui::DragFloat3("##TreeColOff", &proto.colliderOffset.x, 0.05f, -50.0f, 50.0f, "%.2f");
        }
        else if (proto.colliderMode == TerrainTreeColliderMode::PrefabColliders && !proto.prefabUUID.IsValid())
        {
            UI::PropertyLabel("Prefab Status");
            ImGui::TextDisabled("Assign a .rprefab above to use its colliders.");
        }

        UI::PropertyLabel("NavMesh Obstacle");
        changed |= ImGui::Checkbox("##TreeNav", &proto.affectNavMesh);

        UI::EndPropertyTable();
    }
    ImGui::PopID();

    if (changed)
    {
        asset.RebuildDependencies();
        asset.MarkTreesDirty();
        scene.SetDirty(true);
    }

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Auto Populate Props"))
    {
        const float maxTerrainH = std::max(1.0f, asset.GetMaxHeight());
        TerrainBrushController::GetToolState().autoPropMaxHeight = std::min(TerrainBrushController::GetToolState().autoPropMaxHeight, maxTerrainH);
        TerrainBrushController::GetToolState().autoPropMinHeight = std::clamp(TerrainBrushController::GetToolState().autoPropMinHeight, 0.0f, maxTerrainH);

        if (UI::BeginPropertyTable("AutoPropTable"))
        {
            UI::PropertyLabel("Target Count");
            ImGui::DragInt("##AutoPropCount", &TerrainBrushController::GetToolState().autoPropCount, 10.0f, 1, 50000);

            UI::PropertyLabel("Min Spacing (m)");
            ImGui::SliderFloat("##AutoPropSpacing", &TerrainBrushController::GetToolState().autoPropMinSpacing, 0.25f, 50.0f, "%.1f m");

            UI::PropertyLabel("Height Range (m)");
            ImGui::DragFloatRange2("##AutoPropH", &TerrainBrushController::GetToolState().autoPropMinHeight, &TerrainBrushController::GetToolState().autoPropMaxHeight, 0.25f, 0.0f, maxTerrainH, "%.1f", "%.1f");

            UI::PropertyLabel("Slope Range (deg)");
            ImGui::DragFloatRange2("##AutoPropSlope", &TerrainBrushController::GetToolState().autoPropMinSlope, &TerrainBrushController::GetToolState().autoPropMaxSlope, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

            UI::PropertyLabel("Filter By Layer");
            DrawLayerFilterCombo("##AutoPropLayer", asset, TerrainBrushController::GetToolState().autoPropLayerFilter);

            if (TerrainBrushController::GetToolState().autoPropLayerFilter >= 0)
            {
                UI::PropertyLabel("Min Layer Weight");
                ImGui::SliderFloat("##AutoPropLayerW", &TerrainBrushController::GetToolState().autoPropMinLayerWeight, 0.0f, 1.0f, "%.2f");
            }

            UI::PropertyLabel("Seed");
            ImGui::DragInt("##AutoPropSeed", &TerrainBrushController::GetToolState().autoPropSeed, 1.0f, 0, 999999);

            UI::PropertyLabel("Clear Existing");
            ImGui::Checkbox("##AutoPropClear", &TerrainBrushController::GetToolState().autoPropClearExisting);

            UI::EndPropertyTable();
        }

        if (ImGui::Button("Generate Props", ImVec2(-FLT_MIN, 24.0f)))
            AutoPopulateProps(scene, asset, static_cast<uint32_t>(TerrainBrushController::GetToolState().selectedTreeProto));
    }
}

} // namespace rv

