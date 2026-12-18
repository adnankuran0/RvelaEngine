#pragma once
#include <nlohmann/json.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>
#include <cstdint>

namespace rv {

using json = nlohmann::json;

struct FootIKSettings
{
    bool enabled = false;
    float weight = 1.0f;
    std::string pelvisBone;
    std::string leftThighBone;
    std::string leftCalfBone;
    std::string leftFootBone;
    std::string rightThighBone;
    std::string rightCalfBone;
    std::string rightFootBone;
    glm::vec3 poleOffset{ 0.0f, 0.0f, 1.0f };
    float raycastHeight = 0.6f;
    float raycastDistance = 0.45f;
    float footHeightOffset = 0.0f;
    float maxPelvisOffset = 0.4f;
    float pelvisSmoothSpeed = 12.0f;
    float footSmoothSpeed = 16.0f;
    float footRotationWeight = 1.0f;
    float maxFootAngleDeg = 35.0f;
    uint32_t layerMask = 0xFFFFFFFF;
};

struct TwoBoneIKChain
{
    std::string name = "Chain";
    bool enabled = true;
    std::string rootBone;
    std::string midBone;
    std::string tipBone;
    glm::vec3 targetPosition{ 0.0f };
    uint64_t targetEntityUUID = 0;
    bool usePoleVector = false;
    glm::vec3 polePosition{ 0.0f, 0.0f, 1.0f };
    float weight = 1.0f;
};

struct LookAtIKSettings
{
    bool enabled = false;
    std::string boneName;
    glm::vec3 targetPosition{ 0.0f, 1.5f, 2.0f };
    uint64_t targetEntityUUID = 0;
    glm::vec3 forwardAxis{ 0.0f, 0.0f, 1.0f };
    float maxAngleDeg = 70.0f;
    float maxDistance = 0.0f;
    float smoothSpeed = 10.0f;
    float weight = 1.0f;
};

struct IKFootDebugInfo
{
    bool valid = false;
    bool hit = false;
    glm::vec3 rayOrigin{ 0.0f };
    glm::vec3 rayEnd{ 0.0f };
    glm::vec3 hitPoint{ 0.0f };
    glm::vec3 hitNormal{ 0.0f, 1.0f, 0.0f };
    glm::vec3 targetPos{ 0.0f };
    glm::vec3 polePos{ 0.0f };
};

struct IKRuntimeState
{
    float currentPelvisOffset = 0.0f;
    float leftFootOffsetY = 0.0f;
    float rightFootOffsetY = 0.0f;
    float leftFootWeight = 0.0f;
    float rightFootWeight = 0.0f;
    glm::quat leftFootGroundRot{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::quat rightFootGroundRot{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::quat currentLookAtDelta{ 1.0f, 0.0f, 0.0f, 0.0f };
    std::vector<glm::vec3> baseLocalPositions;
    std::vector<glm::quat> baseLocalRotations;
    std::vector<glm::vec3> lastOutputPositions;
    std::vector<glm::quat> lastOutputRotations;
    std::vector<uint8_t> hasBackup;
    IKFootDebugInfo leftFootDebug;
    IKFootDebugInfo rightFootDebug;

    void Reset();
};

struct IKComponent
{
    bool enabled = true;
    float weight = 1.0f;
    FootIKSettings footIK;
    std::vector<TwoBoneIKChain> twoBoneChains;
    LookAtIKSettings lookAt;
    IKRuntimeState runtime;

    json Serialize() const;
    void Deserialize(const json& j);
};

}
