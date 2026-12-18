#pragma once
#include <glm/glm.hpp>
#include "entt/entt.h"
#include <cstdint>

namespace rv {

struct SkeletonComponent;
struct IKComponent;
class SkeletonAsset;
class Scene;

namespace Physics {
class PhysicsWorld;
}

class IKSolver
{
public:
    static void Update(
        SkeletonComponent& skel,
        IKComponent& ik,
        const glm::mat4& entityWorldMatrix,
        entt::entity selfEntity,
        const Scene* scene,
        Physics::PhysicsWorld* physicsWorld,
        float dt);

    static void SolveTwoBone(
        SkeletonComponent& skel,
        const SkeletonAsset& skelAsset,
        const glm::mat4& entityWorldMatrix,
        int32_t rootIdx,
        int32_t midIdx,
        int32_t tipIdx,
        const glm::vec3& targetWorldPos,
        bool usePole,
        const glm::vec3& poleWorldPos,
        float weight);

    static void SolveLookAt(
        SkeletonComponent& skel,
        const SkeletonAsset& skelAsset,
        const glm::mat4& entityWorldMatrix,
        int32_t boneIdx,
        const glm::vec3& targetWorldPos,
        const glm::vec3& localForwardAxis,
        float maxAngleDeg,
        float weight);
};

}
