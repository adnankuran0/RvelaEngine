#pragma once
#include <cstdint>
#include "Core/GraphicsTypes.h"

namespace rv {

struct CameraUBOData
{
    glm::mat4 view;
    glm::mat4 projection;
    glm::mat4 invView;
    glm::mat4 invProjection;
    glm::vec3 camPos;
    float padding0;
    glm::vec2 windowSize;
    float nearPlane;
    float farPlane;
};

struct PointLightUBOData {
    glm::vec4 position;
    glm::vec4 colorIntensity;
    float radius;
    float shadowBias;
    float blurRadius;
    int shadowIndex;
};

struct DirectionalLightUBOData {
    glm::vec4 direction;
    glm::vec4 colorIntensity;
    float shadowBias;
    float blurRadius;
    float normalBias;
    int cascadeCount;
};

struct SpotLightUBOData {
    glm::vec4 position;
    glm::vec4 direction;
    glm::vec4 colorIntensity;
    glm::vec4 cutoffs;
    glm::mat4 lightSpaceMatrix;
};

struct LightUBOData {
    DirectionalLightUBOData dirLight;
    PointLightUBOData pointLights[MaxPointLights];
    SpotLightUBOData spotLights[MaxSpotLights];
    glm::mat4 cascadeMatrices[MaxShadowCascades];
    glm::vec4 cascadeSplits;
    int pointLightCount;
    int spotLightCount;
    int hasDirLight;
    int shadowSettings;
};

}
