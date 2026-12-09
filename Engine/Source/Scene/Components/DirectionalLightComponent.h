#pragma once
#include "glm/glm.hpp"
#include "../nlohmann/json.hpp"

namespace rv {

inline constexpr int NUM_SHADOW_CASCADES = 4;

using json = nlohmann::json;

struct DirectionalLightComponent 
{
public:
    DirectionalLightComponent() = default;
    DirectionalLightComponent(const glm::vec3& color, float intensity) : color(color), intensity(intensity) {}

    glm::vec3 color = glm::vec3(1.0f);
    float intensity = 5.0f;
    float shadowBias = 0.001f;
    float normalBias = 0.008f;
    float blurRadius = 1.0f;
    float shadowDistance = 150.0f;
    float cascadeLambda = 0.85f;
    bool castShadows = true;
    bool contactShadows = true;
    bool reverseCullFace = false;
    bool staticShadow = false;
    bool shadowDirty = true;

    bool lensFlare = true;
    float lensFlareIntensity = 1.0f;
    float lensFlareScale = 1.0f;

    bool hasBakedShadow = false;
    glm::vec3 bakedLightDir{ 0.0f };
    glm::mat4 bakedCascadeMatrices[NUM_SHADOW_CASCADES]{};
    float bakedCascadeSplits[NUM_SHADOW_CASCADES]{};

    json Serialize() const;
    void Deserialize(const json& j);
};

}
