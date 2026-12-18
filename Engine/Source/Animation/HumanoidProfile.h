#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace rv {

class SkeletonAsset;

enum class HumanoidBone : uint8_t
{
    Hips = 0,
    Spine,
    Chest,
    UpperChest,
    Neck,
    Head,

    LeftShoulder,
    LeftUpperArm,
    LeftLowerArm,
    LeftHand,

    RightShoulder,
    RightUpperArm,
    RightLowerArm,
    RightHand,

    LeftUpperLeg,
    LeftLowerLeg,
    LeftFoot,
    LeftToes,

    RightUpperLeg,
    RightLowerLeg,
    RightFoot,
    RightToes,

    Count
};

struct HumanoidProfile
{
    static constexpr size_t BoneCount = static_cast<size_t>(HumanoidBone::Count);

    std::array<int32_t, BoneCount> boneIndices;
    bool isHumanoid = false;
    bool autoTPoseCalibration = true;

    HumanoidProfile()
    {
        Reset();
    }

    void Reset()
    {
        boneIndices.fill(-1);
        isHumanoid = false;
    }

    int32_t GetBoneIndex(HumanoidBone bone) const
    {
        size_t idx = static_cast<size_t>(bone);
        return idx < BoneCount ? boneIndices[idx] : -1;
    }

    void SetBoneIndex(HumanoidBone bone, int32_t skeletonBoneIndex)
    {
        size_t idx = static_cast<size_t>(bone);
        if (idx < BoneCount)
        {
            boneIndices[idx] = skeletonBoneIndex;
            RecomputeValidity();
        }
    }

    bool HasBone(HumanoidBone bone) const
    {
        return GetBoneIndex(bone) >= 0;
    }

    size_t GetMappedBoneCount() const
    {
        size_t count = 0;
        for (int32_t idx : boneIndices)
        {
            if (idx >= 0)
                ++count;
        }
        return count;
    }

    void RecomputeValidity()
    {
        isHumanoid =
            HasBone(HumanoidBone::Hips) &&
            HasBone(HumanoidBone::Spine) &&
            HasBone(HumanoidBone::LeftUpperArm) &&
            HasBone(HumanoidBone::LeftLowerArm) &&
            HasBone(HumanoidBone::RightUpperArm) &&
            HasBone(HumanoidBone::RightLowerArm) &&
            HasBone(HumanoidBone::LeftUpperLeg) &&
            HasBone(HumanoidBone::LeftLowerLeg) &&
            HasBone(HumanoidBone::RightUpperLeg) &&
            HasBone(HumanoidBone::RightLowerLeg);
    }

    static const char* GetHumanoidBoneName(HumanoidBone bone);
    static bool TryParseHumanoidBoneName(const std::string& name, HumanoidBone& outBone);
    static HumanoidProfile AutoDetect(const SkeletonAsset& skeleton);
};

} // namespace rv
