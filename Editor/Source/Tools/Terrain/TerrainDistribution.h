#pragma once

#include <cstddef>
#include <cstdint>

namespace rv {
class Scene;
class TerrainAsset;

namespace TerrainDistribution {

struct DistributionSettings
{
    int seed = 1337;
    float diameter = 22.0f;
    float patchFrequency = 0.58f;
    float sizeVariation = 0.5f;
    float edgeSoftness = 0.55f;
    float scatter = 0.0f;
    float minHeight = 0.0f;
    float maxHeight = 4096.0f;
    float minSlope = 0.0f;
    float maxSlope = 35.0f;
    int layer = -1;
    float minLayerWeight = 0.35f;
    bool replace = false;

    bool operator==(const DistributionSettings&) const = default;
};

float MinPatchDiameter(const TerrainAsset& asset);
void ClampDistributionSettings(const TerrainAsset& asset, DistributionSettings& settings);
void ApplyFolliage(Scene& scene, TerrainAsset& asset, size_t prototype,
                   const DistributionSettings& settings, float density, uint64_t group);
void ApplyProps(Scene& scene, TerrainAsset& asset, size_t prototype, const DistributionSettings& settings,
                int count, int propsPerPatch, float spacing, uint64_t group);
void OnFolliagePrototypeRemoved(const Scene& scene, const TerrainAsset& asset, size_t prototype);
void OnPropPrototypeRemoved(const Scene& scene, const TerrainAsset& asset, size_t prototype);

}
}
