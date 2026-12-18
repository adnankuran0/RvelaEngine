#include "rvelapch.h"
#include "Animation/AnimationRetargeter.h"
#include "Animation/BonePropertyTrack.h"
#include <glm/gtx/quaternion.hpp>
#include <glm/gtx/transform.hpp>
#include <algorithm>
#include <cmath>

namespace rv {

namespace {

constexpr float kMinVectorLength = 1e-5f;
constexpr float kMinTPoseAngleRad = 0.035f; // ~2 degrees
constexpr float kMaxTPoseAngleRad = 1.31f;  // ~75 degrees

glm::quat SafeNormalize(const glm::quat& q)
{
    float len = glm::length(q);
    if (len < 1e-6f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return q / len;
}

glm::quat SafeRotationBetween(const glm::vec3& from, const glm::vec3& to)
{
    float lenFrom = glm::length(from);
    float lenTo = glm::length(to);
    if (lenFrom < kMinVectorLength || lenTo < kMinVectorLength)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    glm::vec3 a = from / lenFrom;
    glm::vec3 b = to / lenTo;
    float d = glm::clamp(glm::dot(a, b), -1.0f, 1.0f);

    if (d > 0.99999f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    if (d < -0.99999f)
    {
        glm::vec3 ortho = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), a);
        if (glm::length2(ortho) < 1e-6f)
            ortho = glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), a);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(ortho));
    }

    return SafeNormalize(glm::rotation(a, b));
}

glm::quat SafeYawRotationBetween(const glm::vec3& fromXZ, const glm::vec3& toXZ)
{
    glm::vec3 a(fromXZ.x, 0.0f, fromXZ.z);
    glm::vec3 b(toXZ.x, 0.0f, toXZ.z);
    float lenA = glm::length(a);
    float lenB = glm::length(b);
    if (lenA < kMinVectorLength || lenB < kMinVectorLength)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    a /= lenA;
    b /= lenB;
    float d = glm::clamp(glm::dot(a, b), -1.0f, 1.0f);

    if (d > 0.99999f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    if (d < -0.99999f)
        return glm::angleAxis(glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));

    return SafeNormalize(glm::rotation(a, b));
}

struct BindSpaceData
{
    std::vector<glm::mat4> modelMatrices;
    std::vector<glm::vec3> modelPositions;
    std::vector<glm::quat> modelRotations;
    std::vector<glm::quat> tPoseModelRotations;
    glm::vec3 leftDir{ 1.0f, 0.0f, 0.0f };
    float hipsHeight = 1.0f;
};

BindSpaceData ComputeBindSpace(const SkeletonAsset& skeleton)
{
    BindSpaceData data;
    const uint32_t boneCount = skeleton.GetBoneCount();
    data.modelMatrices.resize(boneCount, glm::mat4(1.0f));
    data.modelPositions.resize(boneCount, glm::vec3(0.0f));
    data.modelRotations.resize(boneCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));

    for (uint32_t i = 0; i < boneCount; ++i)
    {
        glm::mat4 T = glm::translate(glm::mat4(1.0f), skeleton.GetBindPosition(i));
        glm::mat4 R = glm::mat4_cast(SafeNormalize(skeleton.GetBindRotation(i)));
        glm::mat4 S = glm::scale(glm::mat4(1.0f), skeleton.GetBindScale(i));
        glm::mat4 localMat = T * R * S;

        int32_t parent = skeleton.GetParentIndex(i);
        if (parent >= 0 && parent < static_cast<int32_t>(i))
        {
            data.modelMatrices[i] = data.modelMatrices[parent] * localMat;
            data.modelRotations[i] = SafeNormalize(data.modelRotations[parent] * skeleton.GetBindRotation(i));
        }
        else
        {
            data.modelMatrices[i] = localMat;
            data.modelRotations[i] = SafeNormalize(skeleton.GetBindRotation(i));
        }
        data.modelPositions[i] = glm::vec3(data.modelMatrices[i][3]);
    }

    data.tPoseModelRotations = data.modelRotations;

    const HumanoidProfile& profile = skeleton.GetHumanoidProfile();

    // Determine lateral left direction in XZ plane
    int32_t lUpperArm = profile.GetBoneIndex(HumanoidBone::LeftUpperArm);
    int32_t rUpperArm = profile.GetBoneIndex(HumanoidBone::RightUpperArm);
    if (lUpperArm >= 0 && rUpperArm >= 0)
    {
        glm::vec3 diff = data.modelPositions[lUpperArm] - data.modelPositions[rUpperArm];
        diff.y = 0.0f;
        float len = glm::length(diff);
        if (len > kMinVectorLength)
            data.leftDir = diff / len;
    }

    // Automatic T-Pose arm calibration
    if (profile.autoTPoseCalibration)
    {
        auto calibrateArmChain = [&](HumanoidBone upperBone, HumanoidBone lowerBone, HumanoidBone handBone, const glm::vec3& desiredDir)
        {
            int32_t uIdx = profile.GetBoneIndex(upperBone);
            int32_t lIdx = profile.GetBoneIndex(lowerBone);
            int32_t hIdx = profile.GetBoneIndex(handBone);
            if (uIdx < 0 || lIdx < 0)
                return;

            glm::quat alignUpper(1.0f, 0.0f, 0.0f, 0.0f);
            glm::vec3 upperVec = data.modelPositions[lIdx] - data.modelPositions[uIdx];
            float upperLen = glm::length(upperVec);
            if (upperLen > kMinVectorLength)
            {
                glm::vec3 upperDir = upperVec / upperLen;
                float angle = std::acos(glm::clamp(glm::dot(upperDir, desiredDir), -1.0f, 1.0f));
                if (angle >= kMinTPoseAngleRad && angle <= kMaxTPoseAngleRad)
                {
                    alignUpper = SafeRotationBetween(upperDir, desiredDir);
                    data.tPoseModelRotations[uIdx] = SafeNormalize(alignUpper * data.tPoseModelRotations[uIdx]);
                    data.tPoseModelRotations[lIdx] = SafeNormalize(alignUpper * data.tPoseModelRotations[lIdx]);
                    if (hIdx >= 0)
                        data.tPoseModelRotations[hIdx] = SafeNormalize(alignUpper * data.tPoseModelRotations[hIdx]);
                }
            }

            if (hIdx >= 0)
            {
                glm::vec3 lowerVec = alignUpper * (data.modelPositions[hIdx] - data.modelPositions[lIdx]);
                float lowerLen = glm::length(lowerVec);
                if (lowerLen > kMinVectorLength)
                {
                    glm::vec3 lowerDir = lowerVec / lowerLen;
                    float angle = std::acos(glm::clamp(glm::dot(lowerDir, desiredDir), -1.0f, 1.0f));
                    if (angle >= kMinTPoseAngleRad && angle <= kMaxTPoseAngleRad)
                    {
                        glm::quat alignLower = SafeRotationBetween(lowerDir, desiredDir);
                        data.tPoseModelRotations[lIdx] = SafeNormalize(alignLower * data.tPoseModelRotations[lIdx]);
                        data.tPoseModelRotations[hIdx] = SafeNormalize(alignLower * data.tPoseModelRotations[hIdx]);
                    }
                }
            }
        };

        calibrateArmChain(HumanoidBone::LeftUpperArm, HumanoidBone::LeftLowerArm, HumanoidBone::LeftHand, data.leftDir);
        calibrateArmChain(HumanoidBone::RightUpperArm, HumanoidBone::RightLowerArm, HumanoidBone::RightHand, -data.leftDir);
    }

    // Estimate hips height from bind pose
    int32_t hipsIdx = profile.GetBoneIndex(HumanoidBone::Hips);
    if (hipsIdx >= 0)
    {
        float hipsY = data.modelPositions[hipsIdx].y;
        int32_t lFoot = profile.GetBoneIndex(HumanoidBone::LeftFoot);
        int32_t rFoot = profile.GetBoneIndex(HumanoidBone::RightFoot);

        float groundY = 0.0f;
        if (lFoot >= 0 && rFoot >= 0)
            groundY = std::min(data.modelPositions[lFoot].y, data.modelPositions[rFoot].y);
        else if (lFoot >= 0)
            groundY = data.modelPositions[lFoot].y;
        else if (rFoot >= 0)
            groundY = data.modelPositions[rFoot].y;

        float h = std::abs(hipsY - groundY);
        data.hipsHeight = (h > 1e-4f) ? h : std::max(std::abs(hipsY), 1.0f);
    }

    return data;
}

} // namespace

bool AnimationRetargeter::BuildPlan(
    const Animation::AnimationClip& clip,
    const Ref<SkeletonAsset>& srcSkeleton,
    const Ref<SkeletonAsset>& dstSkeleton,
    RetargetPlan& outPlan)
{
    outPlan = RetargetPlan{};

    if (!srcSkeleton || !srcSkeleton->IsValid() || !dstSkeleton || !dstSkeleton->IsValid())
        return false;

    if (!srcSkeleton->IsHumanoid() || !dstSkeleton->IsHumanoid())
        return false;

    const HumanoidProfile& srcProfile = srcSkeleton->GetHumanoidProfile();
    const HumanoidProfile& dstProfile = dstSkeleton->GetHumanoidProfile();

    BindSpaceData srcBind = ComputeBindSpace(*srcSkeleton);
    BindSpaceData dstBind = ComputeBindSpace(*dstSkeleton);

    outPlan.srcSkeleton = srcSkeleton;
    outPlan.dstSkeleton = dstSkeleton;
    outPlan.facingAlign = SafeYawRotationBetween(srcBind.leftDir, dstBind.leftDir);

    outPlan.srcHipsIndex = srcProfile.GetBoneIndex(HumanoidBone::Hips);
    outPlan.dstHipsIndex = dstProfile.GetBoneIndex(HumanoidBone::Hips);
    if (outPlan.srcHipsIndex >= 0 && outPlan.dstHipsIndex >= 0)
    {
        outPlan.srcHipsBindModelPos = srcBind.modelPositions[outPlan.srcHipsIndex];
        outPlan.dstHipsBindModelPos = dstBind.modelPositions[outPlan.dstHipsIndex];
        outPlan.dstHipsParentIndex = dstSkeleton->GetParentIndex(outPlan.dstHipsIndex);
        if (outPlan.dstHipsParentIndex >= 0)
            outPlan.dstHipsParentBindModelMatInv = glm::inverse(dstBind.modelMatrices[outPlan.dstHipsParentIndex]);
        else
            outPlan.dstHipsParentBindModelMatInv = glm::mat4(1.0f);

        float ratio = (srcBind.hipsHeight > 1e-4f) ? (dstBind.hipsHeight / srcBind.hipsHeight) : 1.0f;
        outPlan.hipsScale = std::clamp(ratio, 0.001f, 100.0f);
    }

    const uint32_t dstBoneCount = dstSkeleton->GetBoneCount();
    outPlan.dstBoneToEntry.assign(dstBoneCount, -1);

    for (size_t i = 0; i < HumanoidProfile::BoneCount; ++i)
    {
        auto hb = static_cast<HumanoidBone>(i);
        int32_t srcIdx = srcProfile.GetBoneIndex(hb);
        int32_t dstIdx = dstProfile.GetBoneIndex(hb);
        if (srcIdx < 0 || dstIdx < 0)
            continue;

        RetargetBoneEntry entry;
        entry.humanoidBone = hb;
        entry.srcBoneIndex = srcIdx;
        entry.dstBoneIndex = dstIdx;
        entry.dstParentIndex = dstSkeleton->GetParentIndex(dstIdx);
        entry.srcTPoseInv = glm::conjugate(srcBind.tPoseModelRotations[srcIdx]);
        entry.dstTPose = dstBind.tPoseModelRotations[dstIdx];

        int32_t entryIndex = static_cast<int32_t>(outPlan.mappedBones.size());
        outPlan.mappedBones.push_back(entry);
        outPlan.dstBoneToEntry[dstIdx] = entryIndex;
    }

    if (outPlan.mappedBones.empty())
        return false;

    outPlan.clipTrackToSrcBone.assign(clip.propertyTracks.size(), -1);
    for (size_t i = 0; i < clip.propertyTracks.size(); ++i)
    {
        const auto& track = clip.propertyTracks[i];
        if (!track) continue;

        auto type = track->GetType();
        if (type != Animation::PropertyType::BoneVec3 && type != Animation::PropertyType::BoneQuat)
            continue;

        int32_t srcBoneIdx = srcSkeleton->FindBoneIndex(track->targetPath);
        outPlan.clipTrackToSrcBone[i] = srcBoneIdx;

        if (srcBoneIdx == outPlan.srcHipsIndex && type == Animation::PropertyType::BoneVec3)
        {
            const auto* boneTrack = static_cast<const Animation::BonePropertyTrack<glm::vec3>*>(track.get());
            if (boneTrack->transformType == Animation::BoneTransformType::Position && !boneTrack->track.keyframes.empty())
                outPlan.srcHasHipsPositionTrack = true;
        }
    }

    outPlan.valid = true;
    return true;
}

void AnimationRetargeter::EvaluatePose(
    const RetargetPlan& plan,
    const Animation::AnimationClip& clip,
    float sampleTime,
    RetargetScratch& scratch,
    std::vector<glm::vec3>& outDstPositions,
    std::vector<glm::quat>& outDstRotations,
    std::vector<glm::vec3>& outDstScales)
{
    if (!plan.valid || !plan.srcSkeleton || !plan.dstSkeleton)
        return;

    const SkeletonAsset& srcSkel = *plan.srcSkeleton;
    const SkeletonAsset& dstSkel = *plan.dstSkeleton;
    const uint32_t srcBoneCount = srcSkel.GetBoneCount();
    const uint32_t dstBoneCount = dstSkel.GetBoneCount();

    scratch.srcLocalPos.resize(srcBoneCount);
    scratch.srcLocalRot.resize(srcBoneCount);
    scratch.srcLocalScale.resize(srcBoneCount);
    scratch.srcModelRot.resize(srcBoneCount);
    scratch.srcModelMat.resize(srcBoneCount);
    scratch.dstModelRot.resize(dstBoneCount);

    for (uint32_t i = 0; i < srcBoneCount; ++i)
    {
        scratch.srcLocalPos[i] = srcSkel.GetBindPosition(i);
        scratch.srcLocalRot[i] = srcSkel.GetBindRotation(i);
        scratch.srcLocalScale[i] = srcSkel.GetBindScale(i);
    }

    const size_t trackCount = clip.propertyTracks.size();
    for (size_t i = 0; i < trackCount; ++i)
    {
        int32_t srcBoneIdx = plan.clipTrackToSrcBone[i];
        if (srcBoneIdx < 0 || static_cast<uint32_t>(srcBoneIdx) >= srcBoneCount)
            continue;

        const auto& propTrack = clip.propertyTracks[i];
        if (!propTrack) continue;

        auto type = propTrack->GetType();
        if (type == Animation::PropertyType::BoneVec3)
        {
            const auto* boneTrack = static_cast<const Animation::BonePropertyTrack<glm::vec3>*>(propTrack.get());
            if (boneTrack->track.keyframes.empty()) continue;

            glm::vec3 val = boneTrack->Sample(sampleTime);
            if (boneTrack->transformType == Animation::BoneTransformType::Position)
                scratch.srcLocalPos[srcBoneIdx] = val;
            else if (boneTrack->transformType == Animation::BoneTransformType::Scale)
                scratch.srcLocalScale[srcBoneIdx] = val;
        }
        else if (type == Animation::PropertyType::BoneQuat)
        {
            const auto* boneTrack = static_cast<const Animation::BonePropertyTrack<glm::quat>*>(propTrack.get());
            if (boneTrack->track.keyframes.empty()) continue;

            if (boneTrack->transformType == Animation::BoneTransformType::Rotation)
                scratch.srcLocalRot[srcBoneIdx] = SafeNormalize(boneTrack->Sample(sampleTime));
        }
    }

    for (uint32_t i = 0; i < srcBoneCount; ++i)
    {
        int32_t parent = srcSkel.GetParentIndex(i);
        if (parent >= 0 && parent < static_cast<int32_t>(i))
        {
            scratch.srcModelRot[i] = SafeNormalize(scratch.srcModelRot[parent] * scratch.srcLocalRot[i]);
        }
        else
        {
            scratch.srcModelRot[i] = SafeNormalize(scratch.srcLocalRot[i]);
        }

        if (plan.srcHasHipsPositionTrack && static_cast<int32_t>(i) <= plan.srcHipsIndex)
        {
            glm::mat4 T = glm::translate(glm::mat4(1.0f), scratch.srcLocalPos[i]);
            glm::mat4 R = glm::mat4_cast(scratch.srcLocalRot[i]);
            glm::mat4 S = glm::scale(glm::mat4(1.0f), scratch.srcLocalScale[i]);
            glm::mat4 localMat = T * R * S;

            if (parent >= 0 && parent < static_cast<int32_t>(i))
                scratch.srcModelMat[i] = scratch.srcModelMat[parent] * localMat;
            else
                scratch.srcModelMat[i] = localMat;
        }
    }

    outDstPositions.resize(dstBoneCount);
    outDstRotations.resize(dstBoneCount);
    outDstScales.resize(dstBoneCount);

    for (uint32_t i = 0; i < dstBoneCount; ++i)
    {
        outDstPositions[i] = dstSkel.GetBindPosition(i);
        outDstRotations[i] = dstSkel.GetBindRotation(i);
        outDstScales[i] = dstSkel.GetBindScale(i);
    }

    if (plan.srcHasHipsPositionTrack && plan.srcHipsIndex >= 0 && plan.dstHipsIndex >= 0)
    {
        glm::vec3 srcHipsPos = glm::vec3(scratch.srcModelMat[plan.srcHipsIndex][3]);
        glm::vec3 srcDelta = srcHipsPos - plan.srcHipsBindModelPos;
        glm::vec3 dstModelPos = plan.dstHipsBindModelPos + (plan.facingAlign * (srcDelta * plan.hipsScale));
        outDstPositions[plan.dstHipsIndex] = glm::vec3(plan.dstHipsParentBindModelMatInv * glm::vec4(dstModelPos, 1.0f));
    }

    const glm::quat facingAlignInv = glm::conjugate(plan.facingAlign);
    for (uint32_t dstIdx = 0; dstIdx < dstBoneCount; ++dstIdx)
    {
        int32_t parent = dstSkel.GetParentIndex(dstIdx);
        glm::quat parentModelRot = (parent >= 0 && parent < static_cast<int32_t>(dstIdx))
            ? scratch.dstModelRot[parent]
            : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

        int32_t entryIdx = plan.dstBoneToEntry[dstIdx];
        if (entryIdx >= 0)
        {
            const RetargetBoneEntry& entry = plan.mappedBones[entryIdx];
            glm::quat deltaSrc = SafeNormalize(scratch.srcModelRot[entry.srcBoneIndex] * entry.srcTPoseInv);
            glm::quat deltaAligned = SafeNormalize(plan.facingAlign * deltaSrc * facingAlignInv);
            glm::quat targetModelRot = SafeNormalize(deltaAligned * entry.dstTPose);

            outDstRotations[dstIdx] = SafeNormalize(glm::conjugate(parentModelRot) * targetModelRot);
            scratch.dstModelRot[dstIdx] = targetModelRot;
        }
        else
        {
            scratch.dstModelRot[dstIdx] = SafeNormalize(parentModelRot * outDstRotations[dstIdx]);
        }
    }
}

std::shared_ptr<Animation::AnimationClip> AnimationRetargeter::BakeClip(
    const Animation::AnimationClip& srcClip,
    const Ref<SkeletonAsset>& srcSkeleton,
    const Ref<SkeletonAsset>& dstSkeleton,
    float sampleRate)
{
    RetargetPlan plan;
    if (!BuildPlan(srcClip, srcSkeleton, dstSkeleton, plan))
        return nullptr;

    auto baked = std::make_shared<Animation::AnimationClip>(srcClip.name);
    baked->duration = srcClip.duration;
    baked->loopMode = srcClip.loopMode;
    baked->positionTrack = srcClip.positionTrack;
    baked->rotationTrack = srcClip.rotationTrack;
    baked->scaleTrack = srcClip.scaleTrack;
    baked->eventTrack = srcClip.eventTrack;
    baked->sourceSkeletonUUID = dstSkeleton->GetUUID();

    // Clone non-bone tracks
    for (const auto& track : srcClip.propertyTracks)
    {
        if (!track) continue;
        auto type = track->GetType();
        if (type != Animation::PropertyType::BoneVec3 && type != Animation::PropertyType::BoneQuat)
            baked->propertyTracks.push_back(track->Clone());
    }

    std::shared_ptr<Animation::BonePropertyTrack<glm::vec3>> hipsPosTrack;
    if (plan.srcHasHipsPositionTrack && plan.dstHipsIndex >= 0)
    {
        hipsPosTrack = std::make_shared<Animation::BonePropertyTrack<glm::vec3>>();
        hipsPosTrack->targetPath = dstSkeleton->GetBoneName(static_cast<uint32_t>(plan.dstHipsIndex));
        hipsPosTrack->propertyName = "local_position";
        hipsPosTrack->transformType = Animation::BoneTransformType::Position;
    }

    std::vector<std::shared_ptr<Animation::BonePropertyTrack<glm::quat>>> rotTracks(plan.mappedBones.size());
    for (size_t i = 0; i < plan.mappedBones.size(); ++i)
    {
        auto rotTrack = std::make_shared<Animation::BonePropertyTrack<glm::quat>>();
        rotTrack->targetPath = dstSkeleton->GetBoneName(static_cast<uint32_t>(plan.mappedBones[i].dstBoneIndex));
        rotTrack->propertyName = "local_rotation";
        rotTrack->transformType = Animation::BoneTransformType::Rotation;
        rotTracks[i] = std::move(rotTrack);
    }

    std::vector<float> sampleTimes;
    if (srcClip.duration <= 0.0f)
    {
        sampleTimes.push_back(0.0f);
    }
    else
    {
        float step = 1.0f / std::max(sampleRate, 1.0f);
        for (float t = 0.0f; t < srcClip.duration - 1e-4f; t += step)
            sampleTimes.push_back(t);
        sampleTimes.push_back(srcClip.duration);
    }

    RetargetScratch scratch;
    std::vector<glm::vec3> dstPos;
    std::vector<glm::quat> dstRot;
    std::vector<glm::vec3> dstScale;

    for (size_t s = 0; s < sampleTimes.size(); ++s)
    {
        float t = sampleTimes[s];
        EvaluatePose(plan, srcClip, t, scratch, dstPos, dstRot, dstScale);

        if (hipsPosTrack)
            hipsPosTrack->track.AddKeyframe(t, dstPos[plan.dstHipsIndex]);

        for (size_t i = 0; i < plan.mappedBones.size(); ++i)
        {
            glm::quat q = dstRot[plan.mappedBones[i].dstBoneIndex];
            if (s > 0 && !rotTracks[i]->track.keyframes.empty())
            {
                const glm::quat& prev = rotTracks[i]->track.keyframes.back().value;
                if (glm::dot(prev, q) < 0.0f)
                    q = -q;
            }
            rotTracks[i]->track.AddKeyframe(t, q);
        }
    }

    if (hipsPosTrack)
        baked->propertyTracks.push_back(std::move(hipsPosTrack));

    for (auto& rt : rotTracks)
        baked->propertyTracks.push_back(std::move(rt));

    return baked;
}

Ref<AnimationLibraryAsset> AnimationRetargeter::BakeLibrary(
    const Ref<AnimationLibraryAsset>& srcLib,
    const Ref<SkeletonAsset>& srcSkeleton,
    const Ref<SkeletonAsset>& dstSkeleton,
    AssetUUID newLibUUID,
    float sampleRate)
{
    if (!srcLib || !srcSkeleton || !dstSkeleton)
        return nullptr;

    auto bakedLib = CreateRef<AnimationLibraryAsset>(newLibUUID);
    bakedLib->SetSourceSkeletonUUID(dstSkeleton->GetUUID());

    for (const auto& [name, clip] : srcLib->GetClips())
    {
        if (!clip) continue;
        auto bakedClip = BakeClip(*clip, srcSkeleton, dstSkeleton, sampleRate);
        if (bakedClip)
            bakedLib->AddClip(bakedClip);
    }

    return bakedLib->IsValid() ? bakedLib : nullptr;
}

} // namespace rv
