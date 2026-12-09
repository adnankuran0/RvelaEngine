#include "rvelapch.h"
#include "DirectionalLightComponent.h"

using namespace rv;

json DirectionalLightComponent::Serialize() const
{
    json j;
    j["color"] = { color.r, color.g, color.b };
    j["intensity"] = intensity;
    j["castShadows"] = castShadows;
    j["contactShadows"] = contactShadows;
    j["reverseCullFace"] = reverseCullFace;
    j["shadowBias"] = shadowBias;
    j["normalBias"] = normalBias;
    j["blurRadius"] = blurRadius;
    j["shadowDistance"] = shadowDistance;
    j["cascadeLambda"] = cascadeLambda;
    j["staticShadow"] = staticShadow;
    j["lensFlare"] = lensFlare;
    j["lensFlareIntensity"] = lensFlareIntensity;
    j["lensFlareScale"] = lensFlareScale;
    return j;
}

void DirectionalLightComponent::Deserialize(const json& j)
{
    auto colorData = j.at("color");
    color = glm::vec3(colorData[0], colorData[1], colorData[2]);
    intensity = j["intensity"];
    castShadows = j["castShadows"];
    if (j.contains("contactShadows")) contactShadows = j["contactShadows"];
    reverseCullFace = j["reverseCullFace"];
    if (j.contains("shadowBias")) shadowBias = j["shadowBias"];
    if (j.contains("normalBias")) normalBias = j["normalBias"];
    if (j.contains("blurRadius")) blurRadius = j["blurRadius"];
    if (j.contains("shadowDistance")) shadowDistance = j["shadowDistance"];
    if (j.contains("cascadeLambda")) cascadeLambda = j["cascadeLambda"];
    if (j.contains("staticShadow")) staticShadow = j["staticShadow"];
    if (j.contains("lensFlare")) lensFlare = j["lensFlare"];
    if (j.contains("lensFlareIntensity")) lensFlareIntensity = j["lensFlareIntensity"];
    if (j.contains("lensFlareScale")) lensFlareScale = j["lensFlareScale"];
    shadowDirty = true;
}
