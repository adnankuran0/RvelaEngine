#pragma once
#include <cstdint>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace rv {

struct SkeletonComponent;

struct SpringBoneEvalSettings
{
    bool enabled = true;
    float weight = 1.0f;
    float stiffnessScale = 1.0f;
    float gravityScale = 1.0f;
    glm::vec3 externalForce{ 0.0f };
};

struct SpringBoneRuntimeState
{
    int32_t boneIndex = -1;
    int32_t groupIndex = -1;
    float normalizedDepth = 0.0f;

    glm::vec3 tipWorldPos{ 0.0f };
    glm::vec3 velocity{ 0.0f };

    glm::vec3 prevOriginWorld{ 0.0f };
    glm::vec3 posOffsetWorld{ 0.0f };
    glm::vec3 posVelocityWorld{ 0.0f };

    glm::vec3 localTipDir{ 0.0f, 1.0f, 0.0f };
    float boneLength = 0.1f;

    glm::vec3 baseLocalPos{ 0.0f };
    glm::quat baseLocalRot{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 lastOutputPos{ 0.0f };
    glm::quat lastOutputRot{ 1.0f, 0.0f, 0.0f, 0.0f };

    bool initialized = false;
};

struct SpringBoneRuntime
{
    uint64_t profileVersion = 0;
    std::vector<SpringBoneRuntimeState> boneStates;

    void Reset()
    {
        profileVersion = 0;
        boneStates.clear();
    }
};

class SpringBoneSolver
{
public:
    static void Update(
        SkeletonComponent& skel,
        const glm::mat4& entityWorldMatrix,
        float dt,
        const SpringBoneEvalSettings& settings = {});
};

}
