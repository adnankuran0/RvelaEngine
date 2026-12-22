#include "rvelapch.h"
#include "Animation/HumanoidProfile.h"
#include "Asset/Types/SkeletonAsset.h"
#include <algorithm>
#include <cctype>

namespace rv {

namespace {

constexpr const char* kHumanoidBoneNames[HumanoidProfile::BoneCount] = {
    "Hips",
    "Spine",
    "Chest",
    "UpperChest",
    "Neck",
    "Head",
    "LeftShoulder",
    "LeftUpperArm",
    "LeftLowerArm",
    "LeftHand",
    "RightShoulder",
    "RightUpperArm",
    "RightLowerArm",
    "RightHand",
    "LeftUpperLeg",
    "LeftLowerLeg",
    "LeftFoot",
    "LeftToes",
    "RightUpperLeg",
    "RightLowerLeg",
    "RightFoot",
    "RightToes"
};

enum class BoneSide : uint8_t
{
    None,
    Left,
    Right
};

std::string ToLowerASCII(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool ContainsAny(const std::string& haystack, std::initializer_list<const char*> needles)
{
    for (const char* n : needles)
    {
        if (haystack.find(n) != std::string::npos)
            return true;
    }
    return false;
}

bool EndsWith(const std::string& s, const std::string& suffix)
{
    return s.size() >= suffix.size() &&
        s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool StartsWith(const std::string& s, const std::string& prefix)
{
    return s.size() >= prefix.size() &&
        s.compare(0, prefix.size(), prefix) == 0;
}

bool ShouldSkipBone(const std::string& lowerName)
{
    if (ContainsAny(lowerName, {
        "j_sec_", "hair", "skirt", "bust", "breast", "eye", "jaw",
        "mouth", "tongue", "thumb", "index", "middle", "ring",
        "pinky", "little", "finger", "twist", "adj_", "cloth",
        "tail", "wing", "_leaf" }))
    {
        return true;
    }

    if (EndsWith(lowerName, "_end") ||
        EndsWith(lowerName, "top_end") ||
        EndsWith(lowerName, "_nub") ||
        EndsWith(lowerName, "effector"))
    {
        return true;
    }

    return false;
}

void EraseAllOccurrences(std::string& s, const std::string& pattern)
{
    size_t pos = 0;
    while ((pos = s.find(pattern, pos)) != std::string::npos)
        s.erase(pos, pattern.size());
}

void StripKnownPrefixes(std::string& s)
{
    static constexpr const char* kPrefixes[] = {
        "mixamorig:",
        "mixamorig_",
        "mixamorig",
        "valvebiped.bip01_",
        "bip001_",
        "bip01_",
        "armature|",
        "cc_base_",
        "def_",
        "def-",
        "j_bip_"
    };

    bool stripped = true;
    while (stripped)
    {
        stripped = false;
        for (const char* prefix : kPrefixes)
        {
            if (StartsWith(s, prefix))
            {
                s.erase(0, std::char_traits<char>::length(prefix));
                stripped = true;
                break;
            }
        }
    }
}

BoneSide ExtractSideAndNormalize(const std::string& lowerName, std::string& outCore)
{
    std::string work = lowerName;

    if (size_t colonPos = work.rfind(':'); colonPos != std::string::npos)
    {
        if (!StartsWith(work, "mixamorig:"))
            work.erase(0, colonPos + 1);
    }

    StripKnownPrefixes(work);

    BoneSide side = BoneSide::None;

    if (StartsWith(work, "l_") || StartsWith(work, "l."))
    {
        side = BoneSide::Left;
        work.erase(0, 2);
    }
    else if (StartsWith(work, "r_") || StartsWith(work, "r."))
    {
        side = BoneSide::Right;
        work.erase(0, 2);
    }
    else if (StartsWith(work, "c_") || StartsWith(work, "c."))
    {
        work.erase(0, 2);
    }

    if (side == BoneSide::None)
    {
        if (EndsWith(work, ".l") || EndsWith(work, "_l") || EndsWith(work, "-l"))
        {
            side = BoneSide::Left;
            work.erase(work.size() - 2);
        }
        else if (EndsWith(work, ".r") || EndsWith(work, "_r") || EndsWith(work, "-r"))
        {
            side = BoneSide::Right;
            work.erase(work.size() - 2);
        }
    }

    std::string compact;
    compact.reserve(work.size());
    for (char ch : work)
    {
        if (ch != '_' && ch != '-' && ch != '.' && ch != ':' && ch != ' ')
            compact.push_back(ch);
    }

    if (side == BoneSide::None)
    {
        if (compact.find("left") != std::string::npos)
        {
            side = BoneSide::Left;
            EraseAllOccurrences(compact, "left");
        }
        else if (compact.find("right") != std::string::npos)
        {
            side = BoneSide::Right;
            EraseAllOccurrences(compact, "right");
        }
    }
    else
    {
        EraseAllOccurrences(compact, "left");
        EraseAllOccurrences(compact, "right");
    }

    outCore = std::move(compact);
    return side;
}

bool TryMapToken(BoneSide side, const std::string& core, HumanoidBone& outBone)
{
    if (side == BoneSide::None)
    {
        if (core == "hips" || core == "pelvis" || core == "hip")
        {
            outBone = HumanoidBone::Hips;
            return true;
        }
        if (core == "spine" || core == "spine0" || core == "spine01")
        {
            outBone = HumanoidBone::Spine;
            return true;
        }
        if (core == "chest" || core == "spine1" || core == "spine02")
        {
            outBone = HumanoidBone::Chest;
            return true;
        }
        if (core == "upperchest" || core == "spine2" || core == "spine03")
        {
            outBone = HumanoidBone::UpperChest;
            return true;
        }
        if (core == "neck" || core == "neck1" || core == "neck01")
        {
            outBone = HumanoidBone::Neck;
            return true;
        }
        if (core == "head" || core == "head1" || core == "head01")
        {
            outBone = HumanoidBone::Head;
            return true;
        }
        return false;
    }

    const bool isLeft = (side == BoneSide::Left);

    if (core == "shoulder" || core == "clavicle" || core == "collar")
    {
        outBone = isLeft ? HumanoidBone::LeftShoulder : HumanoidBone::RightShoulder;
        return true;
    }
    if (core == "upperarm" || core == "arm" || core == "uarm")
    {
        outBone = isLeft ? HumanoidBone::LeftUpperArm : HumanoidBone::RightUpperArm;
        return true;
    }
    if (core == "lowerarm" || core == "forearm" || core == "farm" || core == "elbow")
    {
        outBone = isLeft ? HumanoidBone::LeftLowerArm : HumanoidBone::RightLowerArm;
        return true;
    }
    if (core == "hand" || core == "wrist")
    {
        outBone = isLeft ? HumanoidBone::LeftHand : HumanoidBone::RightHand;
        return true;
    }
    if (core == "upperleg" || core == "upleg" || core == "thigh")
    {
        outBone = isLeft ? HumanoidBone::LeftUpperLeg : HumanoidBone::RightUpperLeg;
        return true;
    }
    if (core == "lowerleg" || core == "leg" || core == "calf" || core == "shin" || core == "knee")
    {
        outBone = isLeft ? HumanoidBone::LeftLowerLeg : HumanoidBone::RightLowerLeg;
        return true;
    }
    if (core == "foot" || core == "ankle")
    {
        outBone = isLeft ? HumanoidBone::LeftFoot : HumanoidBone::RightFoot;
        return true;
    }
    if (core == "toebase" || core == "toes" || core == "toe" || core == "toe0" || core == "toe1" || core == "toe01" || core == "ball" || core == "football")
    {
        outBone = isLeft ? HumanoidBone::LeftToes : HumanoidBone::RightToes;
        return true;
    }

    return false;
}

} // namespace

const char* HumanoidProfile::GetHumanoidBoneName(HumanoidBone bone)
{
    size_t idx = static_cast<size_t>(bone);
    return idx < BoneCount ? kHumanoidBoneNames[idx] : "Unknown";
}

bool HumanoidProfile::TryParseHumanoidBoneName(const std::string& name, HumanoidBone& outBone)
{
    for (size_t i = 0; i < BoneCount; ++i)
    {
        if (name == kHumanoidBoneNames[i])
        {
            outBone = static_cast<HumanoidBone>(i);
            return true;
        }
    }
    return false;
}

HumanoidProfile HumanoidProfile::AutoDetect(const SkeletonAsset& skeleton)
{
    HumanoidProfile profile;
    if (!skeleton.IsValid())
        return profile;

    const uint32_t boneCount = skeleton.GetBoneCount();
    int32_t spine3Fallback = -1;
    for (uint32_t i = 0; i < boneCount; ++i)
    {
        const std::string lowerName = ToLowerASCII(skeleton.GetBoneName(i));
        if (ShouldSkipBone(lowerName))
            continue;

        std::string core;
        BoneSide side = ExtractSideAndNormalize(lowerName, core);
        if (core.empty())
            continue;

        if (side == BoneSide::None && core == "spine3" && spine3Fallback < 0)
            spine3Fallback = static_cast<int32_t>(i);

        HumanoidBone mappedBone{};
        if (TryMapToken(side, core, mappedBone))
        {
            const size_t slot = static_cast<size_t>(mappedBone);
            if (profile.boneIndices[slot] < 0)
                profile.boneIndices[slot] = static_cast<int32_t>(i);
        }
    }

    if (!profile.HasBone(HumanoidBone::Spine) && profile.HasBone(HumanoidBone::Chest))
    {
        profile.boneIndices[static_cast<size_t>(HumanoidBone::Spine)] =
            profile.boneIndices[static_cast<size_t>(HumanoidBone::Chest)];
        profile.boneIndices[static_cast<size_t>(HumanoidBone::Chest)] =
            profile.boneIndices[static_cast<size_t>(HumanoidBone::UpperChest)];
        profile.boneIndices[static_cast<size_t>(HumanoidBone::UpperChest)] = spine3Fallback;
    }

    profile.RecomputeValidity();
    return profile;
}

} // namespace rv
