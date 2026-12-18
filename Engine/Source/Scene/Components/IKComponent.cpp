#include "rvelapch.h"
#include "Scene/Components/IKComponent.h"

namespace rv {

void IKRuntimeState::Reset()
{
    currentPelvisOffset = 0.0f;
    leftFootOffsetY = 0.0f;
    rightFootOffsetY = 0.0f;
    leftFootWeight = 0.0f;
    rightFootWeight = 0.0f;
    leftFootGroundRot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    rightFootGroundRot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    currentLookAtDelta = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    baseLocalPositions.clear();
    baseLocalRotations.clear();
    lastOutputPositions.clear();
    lastOutputRotations.clear();
    hasBackup.clear();
    leftFootDebug = {};
    rightFootDebug = {};
}

json IKComponent::Serialize() const
{
    json j;
    j["enabled"] = enabled;
    j["weight"] = weight;

    json fj;
    fj["enabled"] = footIK.enabled;
    fj["weight"] = footIK.weight;
    fj["pelvisBone"] = footIK.pelvisBone;
    fj["leftThighBone"] = footIK.leftThighBone;
    fj["leftCalfBone"] = footIK.leftCalfBone;
    fj["leftFootBone"] = footIK.leftFootBone;
    fj["rightThighBone"] = footIK.rightThighBone;
    fj["rightCalfBone"] = footIK.rightCalfBone;
    fj["rightFootBone"] = footIK.rightFootBone;
    fj["poleOffset"] = { footIK.poleOffset.x, footIK.poleOffset.y, footIK.poleOffset.z };
    fj["raycastHeight"] = footIK.raycastHeight;
    fj["raycastDistance"] = footIK.raycastDistance;
    fj["footHeightOffset"] = footIK.footHeightOffset;
    fj["maxPelvisOffset"] = footIK.maxPelvisOffset;
    fj["pelvisSmoothSpeed"] = footIK.pelvisSmoothSpeed;
    fj["footSmoothSpeed"] = footIK.footSmoothSpeed;
    fj["footRotationWeight"] = footIK.footRotationWeight;
    fj["maxFootAngleDeg"] = footIK.maxFootAngleDeg;
    fj["layerMask"] = footIK.layerMask;
    j["footIK"] = fj;

    json chains = json::array();
    for (const auto& c : twoBoneChains)
    {
        json cj;
        cj["name"] = c.name;
        cj["enabled"] = c.enabled;
        cj["rootBone"] = c.rootBone;
        cj["midBone"] = c.midBone;
        cj["tipBone"] = c.tipBone;
        cj["targetPosition"] = { c.targetPosition.x, c.targetPosition.y, c.targetPosition.z };
        cj["targetEntityUUID"] = c.targetEntityUUID;
        cj["usePoleVector"] = c.usePoleVector;
        cj["polePosition"] = { c.polePosition.x, c.polePosition.y, c.polePosition.z };
        cj["weight"] = c.weight;
        chains.push_back(std::move(cj));
    }
    j["twoBoneChains"] = chains;

    json lj;
    lj["enabled"] = lookAt.enabled;
    lj["boneName"] = lookAt.boneName;
    lj["targetPosition"] = { lookAt.targetPosition.x, lookAt.targetPosition.y, lookAt.targetPosition.z };
    lj["targetEntityUUID"] = lookAt.targetEntityUUID;
    lj["forwardAxis"] = { lookAt.forwardAxis.x, lookAt.forwardAxis.y, lookAt.forwardAxis.z };
    lj["maxAngleDeg"] = lookAt.maxAngleDeg;
    lj["maxDistance"] = lookAt.maxDistance;
    lj["smoothSpeed"] = lookAt.smoothSpeed;
    lj["weight"] = lookAt.weight;
    j["lookAt"] = lj;

    return j;
}

void IKComponent::Deserialize(const json& j)
{
    enabled = j.value("enabled", true);
    weight = j.value("weight", 1.0f);

    if (j.contains("footIK") && j["footIK"].is_object())
    {
        const auto& fj = j["footIK"];
        footIK.enabled = fj.value("enabled", false);
        footIK.weight = fj.value("weight", 1.0f);
        footIK.pelvisBone = fj.value("pelvisBone", std::string());
        footIK.leftThighBone = fj.value("leftThighBone", std::string());
        footIK.leftCalfBone = fj.value("leftCalfBone", std::string());
        footIK.leftFootBone = fj.value("leftFootBone", std::string());
        footIK.rightThighBone = fj.value("rightThighBone", std::string());
        footIK.rightCalfBone = fj.value("rightCalfBone", std::string());
        footIK.rightFootBone = fj.value("rightFootBone", std::string());
        if (fj.contains("poleOffset") && fj["poleOffset"].is_array() && fj["poleOffset"].size() == 3)
        {
            footIK.poleOffset.x = fj["poleOffset"][0].get<float>();
            footIK.poleOffset.y = fj["poleOffset"][1].get<float>();
            footIK.poleOffset.z = fj["poleOffset"][2].get<float>();
        }
        footIK.raycastHeight = fj.value("raycastHeight", 0.6f);
        footIK.raycastDistance = fj.value("raycastDistance", 0.45f);
        footIK.footHeightOffset = fj.value("footHeightOffset", 0.0f);
        footIK.maxPelvisOffset = fj.value("maxPelvisOffset", 0.4f);
        footIK.pelvisSmoothSpeed = fj.value("pelvisSmoothSpeed", 12.0f);
        footIK.footSmoothSpeed = fj.value("footSmoothSpeed", 16.0f);
        footIK.footRotationWeight = fj.value("footRotationWeight", 1.0f);
        footIK.maxFootAngleDeg = fj.value("maxFootAngleDeg", 35.0f);
        footIK.layerMask = fj.value("layerMask", 0xFFFFFFFFu);
    }

    twoBoneChains.clear();
    if (j.contains("twoBoneChains") && j["twoBoneChains"].is_array())
    {
        for (const auto& cj : j["twoBoneChains"])
        {
            if (!cj.is_object())
                continue;
            TwoBoneIKChain c;
            c.name = cj.value("name", std::string("Chain"));
            c.enabled = cj.value("enabled", true);
            c.rootBone = cj.value("rootBone", std::string());
            c.midBone = cj.value("midBone", std::string());
            c.tipBone = cj.value("tipBone", std::string());
            if (cj.contains("targetPosition") && cj["targetPosition"].is_array() && cj["targetPosition"].size() == 3)
            {
                c.targetPosition.x = cj["targetPosition"][0].get<float>();
                c.targetPosition.y = cj["targetPosition"][1].get<float>();
                c.targetPosition.z = cj["targetPosition"][2].get<float>();
            }
            c.targetEntityUUID = cj.value("targetEntityUUID", uint64_t(0));
            c.usePoleVector = cj.value("usePoleVector", false);
            if (cj.contains("polePosition") && cj["polePosition"].is_array() && cj["polePosition"].size() == 3)
            {
                c.polePosition.x = cj["polePosition"][0].get<float>();
                c.polePosition.y = cj["polePosition"][1].get<float>();
                c.polePosition.z = cj["polePosition"][2].get<float>();
            }
            c.weight = cj.value("weight", 1.0f);
            twoBoneChains.push_back(std::move(c));
        }
    }

    if (j.contains("lookAt") && j["lookAt"].is_object())
    {
        const auto& lj = j["lookAt"];
        lookAt.enabled = lj.value("enabled", false);
        lookAt.boneName = lj.value("boneName", std::string());
        if (lj.contains("targetPosition") && lj["targetPosition"].is_array() && lj["targetPosition"].size() == 3)
        {
            lookAt.targetPosition.x = lj["targetPosition"][0].get<float>();
            lookAt.targetPosition.y = lj["targetPosition"][1].get<float>();
            lookAt.targetPosition.z = lj["targetPosition"][2].get<float>();
        }
        lookAt.targetEntityUUID = lj.value("targetEntityUUID", uint64_t(0));
        if (lj.contains("forwardAxis") && lj["forwardAxis"].is_array() && lj["forwardAxis"].size() == 3)
        {
            lookAt.forwardAxis.x = lj["forwardAxis"][0].get<float>();
            lookAt.forwardAxis.y = lj["forwardAxis"][1].get<float>();
            lookAt.forwardAxis.z = lj["forwardAxis"][2].get<float>();
        }
        lookAt.maxAngleDeg = lj.value("maxAngleDeg", 70.0f);
        lookAt.maxDistance = lj.value("maxDistance", 0.0f);
        lookAt.smoothSpeed = lj.value("smoothSpeed", 10.0f);
        lookAt.weight = lj.value("weight", 1.0f);
    }

    runtime.Reset();
}

}
