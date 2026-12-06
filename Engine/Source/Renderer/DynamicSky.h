#pragma once

#include <glm/glm.hpp>
#include "nlohmann/json.hpp"

namespace rv {

enum class SkyMode : int
{
    HDRI = 0,
    DynamicSky = 1
};

enum class CloudMode : int
{
    None = 0,
    Procedural2D = 1,
    Volumetric = 2
};

struct DynamicSkySettings
{
    // Time & Orbit
    float timeOfDay = 15.0f;
    bool autoAdvanceTime = false;
    float dayLengthSeconds = 300.0f;
    float sunOrbitTilt = 23.5f;
    float sunAzimuthOffset = 0.0f;
    float moonOrbitTilt = 28.0f;
    float moonPhase = 0.75f;

    // Atmosphere
    float rayleighStrength = 1.0f;
    float mieStrength = 1.0f;
    float mieAnisotropy = 0.78f;
    float turbidity = 1.0f;
    float atmosphereExposure = 1.0f;
    glm::vec3 skyTint = glm::vec3(1.0f, 1.0f, 1.0f);
    glm::vec3 horizonTint = glm::vec3(1.0f, 0.92f, 0.85f);
    glm::vec3 groundColor = glm::vec3(0.16f, 0.15f, 0.14f);
    glm::vec3 nightTint = glm::vec3(0.025f, 0.04f, 0.075f);

    // Sun & Moon
    float sunDiskSize = 3.0f;
    float sunIntensity = 20.0f;
    glm::vec3 sunColor = glm::vec3(1.0f, 0.96f, 0.90f);
    float moonDiskSize = 2.0f;
    float moonIntensity = 2.5f;
    glm::vec3 moonColor = glm::vec3(0.85f, 0.90f, 1.0f);
    float moonEarthshine = 0.05f;

    // Night Sky
    float starIntensity = 3.2f;
    float starTwinkleSpeed = 3.0f;
    float milkyWayIntensity = 0.05f;

    // Clouds
    CloudMode cloudMode = CloudMode::Procedural2D;
    float cumulusCoverage = 0.58f;
    float cumulusDensity = 0.52f;
    float cumulusScale = 1.0f;
    float cumulusSpeed = 0.015f;
    float cumulusAltitude = 1800.0f;
    float cirrusCoverage = 0.6f;
    float cirrusScale = 1.5f;
    float cirrusSpeed = 0.008f;
    glm::vec2 windDirection = glm::vec2(0.8f, 0.6f);
    float cloudScattering = 1.0f;

    // Scene Sync & IBL
    bool syncDirectionalLight = true;
    float sunLightIntensity = 5.0f;
    float moonLightIntensity = 0.35f;
    bool syncFogColor = true;
    float iblUpdateAngleThresholdDeg = 1.5f;
    float iblMinUpdateInterval = 0.2f;

    nlohmann::json Serialize() const;
    void Deserialize(const nlohmann::json& j);
};

struct DynamicSkyState
{
    glm::vec3 sunDirection = glm::vec3(0.0f, 1.0f, 0.0f);  // Points toward sun
    glm::vec3 moonDirection = glm::vec3(0.0f, -1.0f, 0.0f); // Points toward moon
    glm::vec3 activeLightDirection = glm::vec3(0.0f, -1.0f, 0.0f); // Light travel dir (for DirectionalLight)
    glm::vec3 activeLightColor = glm::vec3(1.0f);
    float activeLightIntensity = 5.0f;
    glm::vec3 horizonFogColor = glm::vec3(0.65f, 0.75f, 0.85f);
    float dayFactor = 1.0f;   // 1 = full day, 0 = night
    float nightFactor = 0.0f; // 1 = full night, 0 = day
    float starRotation = 0.0f;
    float elapsedTime = 0.0f;
};

class DynamicSky
{
public:
    static DynamicSkyState ComputeState(const DynamicSkySettings& settings, float elapsedTime);
    static glm::vec3 ComputeSunTransmittanceColor(float sunElevation);
};

}
