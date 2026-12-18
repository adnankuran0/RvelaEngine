#pragma once
#include "Animation/HumanoidProfile.h"
#include "Animation/AnimationClip.h"
#include "Asset/Types/SkeletonAsset.h"
#include "Asset/Types/AnimationLibraryAsset.h"
#include "Core/Ref.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <memory>
#include <vector>

namespace rv {

struct RetargetBoneEntry
{
    HumanoidBone humanoidBone = HumanoidBone::Hips;
    int32_t srcBoneIndex = -1;
    int32_t dstBoneIndex = -1;
    int32_t dstParentIndex = -1;
    glm::quat srcTPoseInv{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::quat dstTPose{ 1.0f, 0.0f, 0.0f, 0.0f };
};

struct RetargetPlan
{
    bool valid = false;
    Ref<SkeletonAsset> srcSkeleton;
    Ref<SkeletonAsset> dstSkeleton;

    std::vector<RetargetBoneEntry> mappedBones;
    std::vector<int32_t> dstBoneToEntry;
    std::vector<int32_t> clipTrackToSrcBone;

    int32_t srcHipsIndex = -1;
    int32_t dstHipsIndex = -1;
    int32_t dstHipsParentIndex = -1;

    glm::vec3 srcHipsBindModelPos{ 0.0f };
    glm::vec3 dstHipsBindModelPos{ 0.0f };
    glm::mat4 dstHipsParentBindModelMatInv{ 1.0f };

    float hipsScale = 1.0f;
    glm::quat facingAlign{ 1.0f, 0.0f, 0.0f, 0.0f };
    bool srcHasHipsPositionTrack = false;
};

struct RetargetScratch
{
    std::vector<glm::vec3> srcLocalPos;
    std::vector<glm::quat> srcLocalRot;
    std::vector<glm::vec3> srcLocalScale;
    std::vector<glm::quat> srcModelRot;
    std::vector<glm::mat4> srcModelMat;
    std::vector<glm::quat> dstModelRot;
};

class AnimationRetargeter
{
public:
    static bool BuildPlan(
        const Animation::AnimationClip& clip,
        const Ref<SkeletonAsset>& srcSkeleton,
        const Ref<SkeletonAsset>& dstSkeleton,
        RetargetPlan& outPlan);

    static void EvaluatePose(
        const RetargetPlan& plan,
        const Animation::AnimationClip& clip,
        float sampleTime,
        RetargetScratch& scratch,
        std::vector<glm::vec3>& outDstPositions,
        std::vector<glm::quat>& outDstRotations,
        std::vector<glm::vec3>& outDstScales);

    static std::shared_ptr<Animation::AnimationClip> BakeClip(
        const Animation::AnimationClip& srcClip,
        const Ref<SkeletonAsset>& srcSkeleton,
        const Ref<SkeletonAsset>& dstSkeleton,
        float sampleRate = 30.0f);

    static Ref<AnimationLibraryAsset> BakeLibrary(
        const Ref<AnimationLibraryAsset>& srcLib,
        const Ref<SkeletonAsset>& srcSkeleton,
        const Ref<SkeletonAsset>& dstSkeleton,
        AssetUUID newLibUUID,
        float sampleRate = 30.0f);
};

} // namespace rv
