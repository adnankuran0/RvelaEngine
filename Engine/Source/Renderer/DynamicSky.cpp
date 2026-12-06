#include "rvelapch.h"
#include "DynamicSky.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

using namespace rv;
using json = nlohmann::json;

namespace {

glm::vec3 ComputeOrbitDirection(float hourAngleRad, float tiltDeg, float azimuthOffsetDeg)
{
    float tiltRad = glm::radians(tiltDeg);
    float azimRad = glm::radians(azimuthOffsetDeg);

    float c = std::cos(hourAngleRad);
    float s = std::sin(hourAngleRad);

    glm::vec3 dir(
        c,
        s * std::cos(tiltRad),
        s * std::sin(tiltRad)
    );

    float ca = std::cos(azimRad);
    float sa = std::sin(azimRad);
    glm::vec3 rotated(
        dir.x * ca - dir.z * sa,
        dir.y,
        dir.x * sa + dir.z * ca
    );

    return glm::normalize(rotated);
}

float SmoothStep(float edge0, float edge1, float x)
{
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

glm::vec3 DynamicSky::ComputeSunTransmittanceColor(float sunElevation)
{
    float elev = std::clamp(sunElevation, 0.0f, 1.0f);
    glm::vec3 horizonColor(1.0f, 0.42f, 0.14f);
    glm::vec3 midColor(1.0f, 0.84f, 0.66f);
    glm::vec3 zenithColor(1.0f, 0.98f, 0.95f);

    if (elev < 0.25f)
        return glm::mix(horizonColor, midColor, SmoothStep(0.0f, 0.25f, elev));
    return glm::mix(midColor, zenithColor, SmoothStep(0.25f, 0.85f, elev));
}

DynamicSkyState DynamicSky::ComputeState(const DynamicSkySettings& settings, float elapsedTime)
{
    DynamicSkyState state;
    state.elapsedTime = elapsedTime;

    float wrappedTime = std::fmod(settings.timeOfDay, 24.0f);
    if (wrappedTime < 0.0f)
        wrappedTime += 24.0f;

    float sunHourAngle = ((wrappedTime - 6.0f) / 24.0f) * glm::two_pi<float>();
    float moonHourAngle = sunHourAngle + glm::pi<float>();

    state.sunDirection = ComputeOrbitDirection(sunHourAngle, settings.sunOrbitTilt, settings.sunAzimuthOffset);
    state.moonDirection = ComputeOrbitDirection(moonHourAngle, settings.moonOrbitTilt, settings.sunAzimuthOffset);
    state.starRotation = (wrappedTime / 24.0f) * glm::two_pi<float>();

    float sunY = state.sunDirection.y;
    float moonY = state.moonDirection.y;

    state.dayFactor = SmoothStep(-0.08f, 0.18f, sunY);
    state.nightFactor = 1.0f - SmoothStep(-0.14f, 0.06f, sunY);

    if (sunY >= -0.04f)
    {
        float sunFade = SmoothStep(-0.04f, 0.10f, sunY);
        state.activeLightDirection = glm::normalize(-state.sunDirection);
        state.activeLightColor = ComputeSunTransmittanceColor(sunY) * settings.sunColor;
        state.activeLightIntensity = settings.sunLightIntensity * sunFade;
    }
    else
    {
        float moonFade = SmoothStep(-0.02f, 0.15f, moonY) * (0.25f + 0.75f * settings.moonPhase);
        state.activeLightDirection = glm::normalize(-state.moonDirection);
        state.activeLightColor = settings.moonColor;
        state.activeLightIntensity = settings.moonLightIntensity * moonFade;
    }

    glm::vec3 dayHorizon = glm::vec3(0.58f, 0.73f, 0.90f) * settings.skyTint;
    glm::vec3 twilightHorizon = glm::vec3(0.85f, 0.50f, 0.32f) * settings.horizonTint;
    glm::vec3 nightHorizon = settings.nightTint * 2.2f;

    float twilightWeight = std::exp(-std::pow((sunY - 0.02f) / 0.12f, 2.0f));
    glm::vec3 baseHorizon = glm::mix(nightHorizon, dayHorizon, state.dayFactor);
    state.horizonFogColor = glm::mix(baseHorizon, twilightHorizon, twilightWeight * 0.65f);

    return state;
}

json DynamicSkySettings::Serialize() const
{
    json j;
    j["timeOfDay"] = timeOfDay;
    j["autoAdvanceTime"] = autoAdvanceTime;
    j["dayLengthSeconds"] = dayLengthSeconds;
    j["sunOrbitTilt"] = sunOrbitTilt;
    j["sunAzimuthOffset"] = sunAzimuthOffset;
    j["moonOrbitTilt"] = moonOrbitTilt;
    j["moonPhase"] = moonPhase;

    j["rayleighStrength"] = rayleighStrength;
    j["mieStrength"] = mieStrength;
    j["mieAnisotropy"] = mieAnisotropy;
    j["turbidity"] = turbidity;
    j["atmosphereExposure"] = atmosphereExposure;
    j["skyTint"] = { skyTint.r, skyTint.g, skyTint.b };
    j["horizonTint"] = { horizonTint.r, horizonTint.g, horizonTint.b };
    j["groundColor"] = { groundColor.r, groundColor.g, groundColor.b };
    j["nightTint"] = { nightTint.r, nightTint.g, nightTint.b };

    j["sunDiskSize"] = sunDiskSize;
    j["sunIntensity"] = sunIntensity;
    j["sunColor"] = { sunColor.r, sunColor.g, sunColor.b };
    j["moonDiskSize"] = moonDiskSize;
    j["moonIntensity"] = moonIntensity;
    j["moonColor"] = { moonColor.r, moonColor.g, moonColor.b };
    j["moonEarthshine"] = moonEarthshine;

    j["starIntensity"] = starIntensity;
    j["starTwinkleSpeed"] = starTwinkleSpeed;
    j["milkyWayIntensity"] = milkyWayIntensity;

    j["cloudMode"] = static_cast<int>(cloudMode);
    j["cumulusCoverage"] = cumulusCoverage;
    j["cumulusDensity"] = cumulusDensity;
    j["cumulusScale"] = cumulusScale;
    j["cumulusSpeed"] = cumulusSpeed;
    j["cumulusAltitude"] = cumulusAltitude;
    j["cirrusCoverage"] = cirrusCoverage;
    j["cirrusScale"] = cirrusScale;
    j["cirrusSpeed"] = cirrusSpeed;
    j["windDirection"] = { windDirection.x, windDirection.y };
    j["cloudScattering"] = cloudScattering;

    j["syncDirectionalLight"] = syncDirectionalLight;
    j["sunLightIntensity"] = sunLightIntensity;
    j["moonLightIntensity"] = moonLightIntensity;
    j["syncFogColor"] = syncFogColor;
    j["iblUpdateAngleThresholdDeg"] = iblUpdateAngleThresholdDeg;
    j["iblMinUpdateInterval"] = iblMinUpdateInterval;
    return j;
}

void DynamicSkySettings::Deserialize(const json& j)
{
    auto readVec3 = [&](const char* key, glm::vec3& out) {
        if (j.contains(key) && j[key].is_array() && j[key].size() >= 3)
            out = glm::vec3(j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>());
    };

    if (j.contains("timeOfDay")) timeOfDay = j["timeOfDay"];
    if (j.contains("autoAdvanceTime")) autoAdvanceTime = j["autoAdvanceTime"];
    if (j.contains("dayLengthSeconds")) dayLengthSeconds = j["dayLengthSeconds"];
    if (j.contains("sunOrbitTilt")) sunOrbitTilt = j["sunOrbitTilt"];
    if (j.contains("sunAzimuthOffset")) sunAzimuthOffset = j["sunAzimuthOffset"];
    if (j.contains("moonOrbitTilt")) moonOrbitTilt = j["moonOrbitTilt"];
    if (j.contains("moonPhase")) moonPhase = j["moonPhase"];

    if (j.contains("rayleighStrength")) rayleighStrength = j["rayleighStrength"];
    if (j.contains("mieStrength")) mieStrength = j["mieStrength"];
    if (j.contains("mieAnisotropy")) mieAnisotropy = j["mieAnisotropy"];
    if (j.contains("turbidity")) turbidity = j["turbidity"];
    if (j.contains("atmosphereExposure")) atmosphereExposure = j["atmosphereExposure"];
    readVec3("skyTint", skyTint);
    readVec3("horizonTint", horizonTint);
    readVec3("groundColor", groundColor);
    readVec3("nightTint", nightTint);

    if (j.contains("sunDiskSize")) sunDiskSize = j["sunDiskSize"];
    if (j.contains("sunIntensity")) sunIntensity = j["sunIntensity"];
    readVec3("sunColor", sunColor);
    if (j.contains("moonDiskSize")) moonDiskSize = j["moonDiskSize"];
    if (j.contains("moonIntensity")) moonIntensity = j["moonIntensity"];
    readVec3("moonColor", moonColor);
    if (j.contains("moonEarthshine")) moonEarthshine = j["moonEarthshine"];

    if (j.contains("starIntensity")) starIntensity = j["starIntensity"];
    if (j.contains("starTwinkleSpeed")) starTwinkleSpeed = j["starTwinkleSpeed"];
    if (j.contains("milkyWayIntensity")) milkyWayIntensity = j["milkyWayIntensity"];

    if (j.contains("cloudMode")) cloudMode = static_cast<CloudMode>(j["cloudMode"].get<int>());
    if (j.contains("cumulusCoverage")) cumulusCoverage = j["cumulusCoverage"];
    if (j.contains("cumulusDensity")) cumulusDensity = j["cumulusDensity"];
    if (j.contains("cumulusScale")) cumulusScale = j["cumulusScale"];
    if (j.contains("cumulusSpeed")) cumulusSpeed = j["cumulusSpeed"];
    if (j.contains("cumulusAltitude")) cumulusAltitude = j["cumulusAltitude"];
    if (j.contains("cirrusCoverage")) cirrusCoverage = j["cirrusCoverage"];
    if (j.contains("cirrusScale")) cirrusScale = j["cirrusScale"];
    if (j.contains("cirrusSpeed")) cirrusSpeed = j["cirrusSpeed"];
    if (j.contains("windDirection") && j["windDirection"].is_array() && j["windDirection"].size() >= 2)
        windDirection = glm::vec2(j["windDirection"][0].get<float>(), j["windDirection"][1].get<float>());
    if (j.contains("cloudScattering")) cloudScattering = j["cloudScattering"];

    if (j.contains("syncDirectionalLight")) syncDirectionalLight = j["syncDirectionalLight"];
    if (j.contains("sunLightIntensity")) sunLightIntensity = j["sunLightIntensity"];
    if (j.contains("moonLightIntensity")) moonLightIntensity = j["moonLightIntensity"];
    if (j.contains("syncFogColor")) syncFogColor = j["syncFogColor"];
    if (j.contains("iblUpdateAngleThresholdDeg")) iblUpdateAngleThresholdDeg = j["iblUpdateAngleThresholdDeg"];
    if (j.contains("iblMinUpdateInterval")) iblMinUpdateInterval = j["iblMinUpdateInterval"];
}
