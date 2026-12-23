#include "editorpch.h"
#include "TerrainBrush.h"
#include "Commands/CommandHistory.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cmath>

namespace rv {

void TerrainBrush::Paint(TerrainAsset& asset,
                   const glm::vec3& centerLocal,
                   float localRadius,
                   float dt,
                   bool shiftDown, const BrushAlphaMask* mask)
{
    const uint32_t res = asset.GetSplatResolution();
    if (res == 0 || localRadius <= 1e-4f)
        return;

    const int targetLayer = std::clamp(GetToolState().selectedLayer, 0, static_cast<int>(MAX_TERRAIN_LAYERS) - 1);
    if (!asset.GetLayer(targetLayer).enabled)
    {
        asset.GetLayerMutable(targetLayer).enabled = true;
        asset.MarkLayersDirty();
    }

    const BrushDabSampler sampler = MakeBrushDabSampler(localRadius, mask);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    auto& splat0 = asset.GetSplatMapMutable(0);
    auto& splat1 = asset.GetSplatMapMutable(1);
    const float desiredWeight = shiftDown ? 0.0f : GetToolState().paintTargetWeight;

    for (uint32_t z = minZ; z <= maxZ; ++z)
    {
        float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = minX; x <= maxX; ++x)
        {
            float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            glm::vec2 p = asset.UVToLocalXZ(u, v);
            float falloffW = sampler.Sample(p.x - centerLocal.x, p.y - centerLocal.z);
            if (falloffW <= 0.0f)
                continue;

            const size_t baseIdx = (static_cast<size_t>(z) * res + x) * 4;
            std::array<float, 8> weights{};
            for (int c = 0; c < 4; ++c)
            {
                weights[c] = static_cast<float>(splat0[baseIdx + c]) / 255.0f;
                weights[4 + c] = static_cast<float>(splat1[baseIdx + c]) / 255.0f;
            }

            float alpha = std::clamp(falloffW * GetToolState().brushStrength * dt * 12.0f, 0.0f, 1.0f);
            float newTargetW = glm::mix(weights[targetLayer], desiredWeight, alpha);
            weights[targetLayer] = std::clamp(newTargetW, 0.0f, 1.0f);

            float otherSum = 0.0f;
            for (int i = 0; i < 8; ++i)
            {
                if (i != targetLayer)
                    otherSum += weights[i];
            }

            float remaining = std::max(0.0f, 1.0f - weights[targetLayer]);
            if (otherSum > 1e-5f)
            {
                float scale = remaining / otherSum;
                for (int i = 0; i < 8; ++i)
                {
                    if (i != targetLayer)
                        weights[i] *= scale;
                }
            }
            else if (remaining > 1e-5f)
            {
                int fallbackLayer = (targetLayer == 0) ? 1 : 0;
                weights[fallbackLayer] = remaining;
            }

            for (int c = 0; c < 4; ++c)
            {
                splat0[baseIdx + c] = static_cast<uint8_t>(std::clamp(std::round(weights[c] * 255.0f), 0.0f, 255.0f));
                splat1[baseIdx + c] = static_cast<uint8_t>(std::clamp(std::round(weights[4 + c] * 255.0f), 0.0f, 255.0f));
            }
        }
    }

    asset.MarkSplatsDirty(minX, minZ, maxX, maxZ);
    GetActiveStroke().splatRect.Expand(minX, minZ, maxX, maxZ);
}


void TerrainBrush::FillLayer(Scene& scene, TerrainAsset& asset, int selected)
{
    const uint32_t res = asset.GetSplatResolution();
    if (res > 0)
    {
        TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
        auto before0 = asset.GetSplatMap(0);
        auto before1 = asset.GetSplatMap(1);

        auto& dst0 = asset.GetSplatMapMutable(0);
        auto& dst1 = asset.GetSplatMapMutable(1);
        std::fill(dst0.begin(), dst0.end(), 0);
        std::fill(dst1.begin(), dst1.end(), 0);

        const size_t pixelCount = static_cast<size_t>(res) * res;
        if (selected < 4)
        {
            for (size_t p = 0; p < pixelCount; ++p)
                dst0[p * 4 + selected] = 255;
        }
        else
        {
            int ch = selected - 4;
            for (size_t p = 0; p < pixelCount; ++p)
                dst1[p * 4 + ch] = 255;
        }

        asset.GetLayerMutable(selected).enabled = true;
        asset.MarkLayersDirty();
        asset.MarkAllSplatsDirty();

        CommandHistory::Get().Execute(std::make_unique<TerrainSplatStrokeCommand>(
            asset.GetUUID(), fullRect,
            std::move(before0), std::move(before1),
            asset.GetSplatMap(0), asset.GetSplatMap(1),
            "Fill Terrain Layer"));
        scene.SetDirty(true);
    }
}

}
