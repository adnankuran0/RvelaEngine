#pragma once
#include "Animation/AnimationEvent.h"
#include "Animation/AnimationRetargeter.h"
#include "Asset/AssetUUID.h"
#include <entt/entt.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace rv {

class Scene;
struct SkeletonComponent;
struct AnimatorComponent;
struct TransformComponent;

namespace Animation {
struct AnimationClip;
class IPropertyTrack;
}

class AnimationSystem
{
public:
    AnimationSystem(Scene& scene) : m_Scene(scene) {}
    void OnStart();
    void Update(float dt);
    void EvaluateClipAtTime(entt::entity entity, const Animation::AnimationClip& clip, float time);

    static void UpdateSkeletonBones(SkeletonComponent& skel);
    static void ApplyBoneTrack(const Animation::IPropertyTrack& track, SkeletonComponent& skel, float time);

    std::vector<Animation::AnimationDispatchEvent> FlushEvents()
    {
        return std::move(m_EventQueue);
    }

    void InvalidateRetargetCache()
    {
        m_RetargetCache.clear();
        m_BoneIndexCache.clear();
    }

private:
    struct ClipSkeletonKey
    {
        const Animation::AnimationClip* clip = nullptr;
        AssetUUID skeletonUUID;

        bool operator==(const ClipSkeletonKey& other) const noexcept
        {
            return clip == other.clip && skeletonUUID == other.skeletonUUID;
        }
    };

    struct ClipSkeletonKeyHash
    {
        size_t operator()(const ClipSkeletonKey& key) const noexcept
        {
            size_t h1 = std::hash<const void*>{}(key.clip);
            size_t h2 = std::hash<AssetUUID>{}(key.skeletonUUID);
            return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
        }
    };

    struct PoseBuffer
    {
        glm::vec3 position{ 0.0f };
        glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec3 scale{ 1.0f };
        bool hasPosition = false;
        bool hasRotation = false;
        bool hasScale = false;

        std::vector<glm::vec3> bonePositions;
        std::vector<glm::quat> boneRotations;
        std::vector<glm::vec3> boneScales;
    };

    entt::entity ResolveAnimPath(entt::entity root, const std::string& path);
    entt::entity ResolveAnimPathCached(entt::entity root, const std::string& path);
    const std::vector<int32_t>* GetOrBuildBoneCache(const Animation::AnimationClip& clip, const SkeletonComponent& skel);
    const RetargetPlan* GetOrBuildRetargetPlan(const Animation::AnimationClip& clip, const SkeletonComponent& skel);

    void SampleClipPose(
        const Animation::AnimationClip& clip,
        float sampleTime,
        const SkeletonComponent* skel,
        PoseBuffer& outPose);

    void UpdateAnimationTree(
        entt::entity entity,
        AnimatorComponent& animator,
        TransformComponent& transform,
        SkeletonComponent* skel,
        float dt);

    std::vector<Animation::AnimationDispatchEvent> m_EventQueue;
    std::unordered_map<ClipSkeletonKey, std::vector<int32_t>, ClipSkeletonKeyHash> m_BoneIndexCache;
    std::unordered_map<ClipSkeletonKey, RetargetPlan, ClipSkeletonKeyHash> m_RetargetCache;
    std::unordered_map<entt::entity, std::unordered_map<std::string, entt::entity>> m_PathCache;

    RetargetScratch m_RetargetScratch;
    PoseBuffer m_CurrentPose;
    PoseBuffer m_PreviousPose;
    PoseBuffer m_BlendedPose;
    PoseBuffer m_TreeBasePose;
    PoseBuffer m_TreeOverlayPose;
    PoseBuffer m_TreeTempPoseA;
    PoseBuffer m_TreeTempPoseB;

    Scene& m_Scene;
};

}
