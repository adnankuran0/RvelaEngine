#pragma once

#include "Asset/Types/SkeletonAsset.h"
#include "Animation/HumanoidProfile.h"
#include "Animation/SpringBoneProfile.h"
#include "Scene/Components/IKComponent.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

namespace rv {

enum class AutoSetupMode : uint8_t
{
    Replace = 0,
    Merge = 1
};

struct FootIKAutoSetupResult
{
    int bonesAssigned = 0;
};

struct SpringBoneAutoSetupResult
{
    int groupsAdded = 0;
    int collidersAdded = 0;
};

namespace RigAutoSetup
{
    inline std::string ToLowerAscii(const std::string& str)
    {
        std::string out;
        out.reserve(str.size());
        for (unsigned char c : str)
            out.push_back(static_cast<char>(std::tolower(c)));
        return out;
    }

    inline bool ContainsAny(const std::string& lower, std::initializer_list<const char*> keywords)
    {
        for (const char* kw : keywords)
        {
            if (lower.find(kw) != std::string::npos)
                return true;
        }
        return false;
    }

    inline HumanoidProfile GetEffectiveHumanoidProfile(const SkeletonAsset& skel)
    {
        if (skel.IsHumanoid())
            return skel.GetHumanoidProfile();
        return HumanoidProfile::AutoDetect(skel);
    }

    inline std::vector<glm::mat4> ComputeBindModelMatrices(const SkeletonAsset& skel)
    {
        const uint32_t count = skel.GetBoneCount();
        std::vector<glm::mat4> modelMats(count, glm::mat4(1.0f));
        std::vector<uint8_t> computed(count, 0);

        auto computeBone = [&](auto&& self, uint32_t idx) -> const glm::mat4&
        {
            if (computed[idx])
                return modelMats[idx];

            glm::mat4 local = glm::translate(glm::mat4(1.0f), skel.GetBindPosition(idx))
                * glm::mat4_cast(skel.GetBindRotation(idx))
                * glm::scale(glm::mat4(1.0f), skel.GetBindScale(idx));

            int32_t parentIdx = skel.GetParentIndex(idx);
            if (parentIdx >= 0 && static_cast<uint32_t>(parentIdx) < count && static_cast<uint32_t>(parentIdx) != idx)
                modelMats[idx] = self(self, static_cast<uint32_t>(parentIdx)) * local;
            else
                modelMats[idx] = local;

            computed[idx] = 1;
            return modelMats[idx];
        };

        for (uint32_t i = 0; i < count; ++i)
            computeBone(computeBone, i);

        return modelMats;
    }

    inline bool IsLeftSideName(const std::string& lower)
    {
        if (lower.find("left") != std::string::npos)
            return true;
        if (lower.size() >= 2)
        {
            std::string tail = lower.substr(lower.size() - 2);
            if (tail == "_l" || tail == ".l" || tail == "-l")
                return true;
            std::string head = lower.substr(0, 2);
            if (head == "l_" || head == "l." || head == "l-")
                return true;
        }
        return lower.find("_l_") != std::string::npos || lower.find(".l.") != std::string::npos;
    }

    inline bool IsRightSideName(const std::string& lower)
    {
        if (lower.find("right") != std::string::npos)
            return true;
        if (lower.size() >= 2)
        {
            std::string tail = lower.substr(lower.size() - 2);
            if (tail == "_r" || tail == ".r" || tail == "-r")
                return true;
            std::string head = lower.substr(0, 2);
            if (head == "r_" || head == "r." || head == "r-")
                return true;
        }
        return lower.find("_r_") != std::string::npos || lower.find(".r.") != std::string::npos;
    }

    inline int32_t FindLowestCommonAncestor(const SkeletonAsset& skel, int32_t a, int32_t b)
    {
        if (a < 0 || b < 0)
            return -1;
        const uint32_t count = skel.GetBoneCount();
        std::unordered_set<int32_t> ancestors;
        int32_t cur = a;
        uint32_t guard = 0;
        while (cur >= 0 && static_cast<uint32_t>(cur) < count && guard++ < count)
        {
            ancestors.insert(cur);
            cur = skel.GetParentIndex(static_cast<uint32_t>(cur));
        }
        cur = b;
        guard = 0;
        while (cur >= 0 && static_cast<uint32_t>(cur) < count && guard++ < count)
        {
            if (ancestors.count(cur))
                return cur;
            cur = skel.GetParentIndex(static_cast<uint32_t>(cur));
        }
        return -1;
    }

    inline bool HasExistingFootIKSetup(const FootIKSettings& f)
    {
        return !f.pelvisBone.empty()
            || !f.leftThighBone.empty()
            || !f.leftCalfBone.empty()
            || !f.leftFootBone.empty()
            || !f.rightThighBone.empty()
            || !f.rightCalfBone.empty()
            || !f.rightFootBone.empty();
    }

    // Assigns Foot IK bone names only; leaves numeric parameters at their defaults.
    inline FootIKAutoSetupResult AutoSetupFootIK(const SkeletonAsset& skel, FootIKSettings& outSettings, AutoSetupMode mode = AutoSetupMode::Replace)
    {
        FootIKAutoSetupResult result;
        const uint32_t boneCount = skel.GetBoneCount();
        if (boneCount == 0)
            return result;

        const HumanoidProfile hp = GetEffectiveHumanoidProfile(skel);

        int32_t pelvis = hp.GetBoneIndex(HumanoidBone::Hips);
        int32_t lThigh = hp.GetBoneIndex(HumanoidBone::LeftUpperLeg);
        int32_t lCalf  = hp.GetBoneIndex(HumanoidBone::LeftLowerLeg);
        int32_t lFoot  = hp.GetBoneIndex(HumanoidBone::LeftFoot);
        int32_t rThigh = hp.GetBoneIndex(HumanoidBone::RightUpperLeg);
        int32_t rCalf  = hp.GetBoneIndex(HumanoidBone::RightLowerLeg);
        int32_t rFoot  = hp.GetBoneIndex(HumanoidBone::RightFoot);

        for (uint32_t i = 0; i < boneCount; ++i)
        {
            std::string lower = ToLowerAscii(skel.GetBoneName(i));
            const bool isL = IsLeftSideName(lower);
            const bool isR = IsRightSideName(lower);

            if (pelvis < 0 && !isL && !isR && ContainsAny(lower, { "pelvis", "hips", "hip", "root_hips" }))
                pelvis = static_cast<int32_t>(i);

            if (isL)
            {
                if (lFoot < 0 && ContainsAny(lower, { "foot", "ankle" }) && !ContainsAny(lower, { "toe", "ball" }))
                    lFoot = static_cast<int32_t>(i);
                else if (lCalf < 0 && ContainsAny(lower, { "calf", "shin", "lowerleg", "lowleg", "leg_lower", "knee" }))
                    lCalf = static_cast<int32_t>(i);
                else if (lThigh < 0 && ContainsAny(lower, { "thigh", "upleg", "upperleg", "leg_upper" }))
                    lThigh = static_cast<int32_t>(i);
            }
            else if (isR)
            {
                if (rFoot < 0 && ContainsAny(lower, { "foot", "ankle" }) && !ContainsAny(lower, { "toe", "ball" }))
                    rFoot = static_cast<int32_t>(i);
                else if (rCalf < 0 && ContainsAny(lower, { "calf", "shin", "lowerleg", "lowleg", "leg_lower", "knee" }))
                    rCalf = static_cast<int32_t>(i);
                else if (rThigh < 0 && ContainsAny(lower, { "thigh", "upleg", "upperleg", "leg_upper" }))
                    rThigh = static_cast<int32_t>(i);
            }
        }

        auto safeParent = [&](int32_t idx) -> int32_t {
            if (idx < 0 || static_cast<uint32_t>(idx) >= boneCount)
                return -1;
            return skel.GetParentIndex(static_cast<uint32_t>(idx));
        };

        if (lFoot >= 0)
        {
            if (lCalf < 0) lCalf = safeParent(lFoot);
            if (lThigh < 0 && lCalf >= 0) lThigh = safeParent(lCalf);
        }
        if (rFoot >= 0)
        {
            if (rCalf < 0) rCalf = safeParent(rFoot);
            if (rThigh < 0 && rCalf >= 0) rThigh = safeParent(rCalf);
        }
        if (pelvis < 0 && lThigh >= 0 && rThigh >= 0)
            pelvis = FindLowestCommonAncestor(skel, lThigh, rThigh);

        auto assignBone = [&](std::string& field, int32_t boneIdx)
        {
            if (boneIdx < 0 || static_cast<uint32_t>(boneIdx) >= boneCount)
                return;
            if (mode == AutoSetupMode::Merge && !field.empty())
                return;
            field = skel.GetBoneName(static_cast<uint32_t>(boneIdx));
            ++result.bonesAssigned;
        };

        assignBone(outSettings.pelvisBone, pelvis);
        assignBone(outSettings.leftThighBone, lThigh);
        assignBone(outSettings.leftCalfBone, lCalf);
        assignBone(outSettings.leftFootBone, lFoot);
        assignBone(outSettings.rightThighBone, rThigh);
        assignBone(outSettings.rightCalfBone, rCalf);
        assignBone(outSettings.rightFootBone, rFoot);

        if (result.bonesAssigned > 0 || HasExistingFootIKSetup(outSettings))
            outSettings.enabled = true;

        return result;
    }

    inline bool HasExistingSpringBoneSetup(const SpringBoneProfile& profile)
    {
        return !profile.groups.empty() || !profile.colliders.empty();
    }

    // Attempts to build a wildcard pattern covering a set of root bone names
    // without matching any non-root bone in the skeleton.
    inline std::string TryBuildCleanWildcardPattern(const SkeletonAsset& skel, const std::vector<uint32_t>& rootIndices)
    {
        if (rootIndices.size() < 2)
            return {};

        std::string prefix = skel.GetBoneName(rootIndices[0]);
        std::string suffix = prefix;

        for (size_t i = 1; i < rootIndices.size(); ++i)
        {
            const std::string& name = skel.GetBoneName(rootIndices[i]);

            size_t p = 0;
            while (p < prefix.size() && p < name.size() && prefix[p] == name[p])
                ++p;
            prefix.resize(p);

            size_t s = 0;
            while (s < suffix.size() && s < name.size()
                && suffix[suffix.size() - 1 - s] == name[name.size() - 1 - s])
                ++s;
            suffix = suffix.substr(suffix.size() - s);
        }

        if (prefix.size() + suffix.size() < 3)
            return {};

        std::string pattern = prefix + "*" + suffix;

        std::unordered_set<uint32_t> targetSet(rootIndices.begin(), rootIndices.end());
        const uint32_t boneCount = skel.GetBoneCount();
        for (uint32_t i = 0; i < boneCount; ++i)
        {
            const bool matched = SpringBoneGroup::MatchBonePattern(pattern, skel.GetBoneName(i));
            const bool shouldMatch = targetSet.count(i) > 0;
            if (matched != shouldMatch)
                return {};
        }

        return pattern;
    }

    inline SpringBoneAutoSetupResult AutoSetupSpringBones(const SkeletonAsset& skel, SpringBoneProfile& outProfile, AutoSetupMode mode = AutoSetupMode::Replace)
    {
        SpringBoneAutoSetupResult result;
        const uint32_t boneCount = skel.GetBoneCount();
        if (boneCount == 0)
            return result;

        if (mode == AutoSetupMode::Replace)
        {
            outProfile.groups.clear();
            outProfile.colliders.clear();
        }

        const HumanoidProfile hp = GetEffectiveHumanoidProfile(skel);
        const auto modelMats = ComputeBindModelMatrices(skel);

        std::unordered_set<int32_t> coreBones;
        for (size_t b = 0; b < HumanoidProfile::BoneCount; ++b)
        {
            int32_t idx = hp.GetBoneIndex(static_cast<HumanoidBone>(b));
            if (idx >= 0)
                coreBones.insert(idx);
        }

        enum class SpringCategory : uint8_t
        {
            None = 0,
            Hair,
            Cloth,
            SoftBody,
            TailOrEar,
            Accessory
        };

        auto classifyBone = [&](uint32_t idx) -> SpringCategory
        {
            if (coreBones.count(static_cast<int32_t>(idx)))
                return SpringCategory::None;

            std::string lower = ToLowerAscii(skel.GetBoneName(idx));
            if (ContainsAny(lower, { "ik_", "_ik", "pole", "target", "root", "armature", "camera", "weapon", "gun", "sword" }))
                return SpringCategory::None;

            if (ContainsAny(lower, { "breast", "bust", "boob", "mune", "oppai", "pectoral", "jiggle", "butt", "glute", "cheek" }))
                return SpringCategory::SoftBody;

            if (ContainsAny(lower, { "hair", "ponytail", "pigtail", "twintail", "bang", "fringe", "ahoge", "braid", "strand", "tress", "kami", "maegami", "yokogami", "ushirogami", "mane", "whisker" }))
                return SpringCategory::Hair;

            if (ContainsAny(lower, { "skirt", "cape", "cloak", "coat", "dress", "ribbon", "scarf", "necktie", "tie", "sleeve", "apron", "belt", "strap", "tassel", "cloth", "sash", "robe", "frill", "lace", "drape", "mantle", "veil", "collar", "hood", "flap", "hem", "tunic", "loincloth", "tabard" }))
                return SpringCategory::Cloth;

            if (ContainsAny(lower, { "tail", "shippo", "ear", "mimi", "wing", "feather" }))
                return SpringCategory::TailOrEar;

            if (ContainsAny(lower, { "chain", "pendant", "earring", "pouch", "charm", "bell", "keychain" }))
                return SpringCategory::Accessory;

            return SpringCategory::None;
        };

        std::vector<SpringCategory> categories(boneCount, SpringCategory::None);
        for (uint32_t i = 0; i < boneCount; ++i)
            categories[i] = classifyBone(i);

        // Collect root bones grouped by category
        std::map<SpringCategory, std::vector<uint32_t>> rootsByCategory;
        for (uint32_t i = 0; i < boneCount; ++i)
        {
            SpringCategory cat = categories[i];
            if (cat == SpringCategory::None)
                continue;

            int32_t parentIdx = skel.GetParentIndex(i);
            if (parentIdx >= 0 && static_cast<uint32_t>(parentIdx) < boneCount && categories[static_cast<uint32_t>(parentIdx)] == cat)
                continue;

            rootsByCategory[cat].push_back(i);
        }

        auto hasGroupPattern = [&](const std::string& pattern) -> bool
        {
            for (const auto& g : outProfile.groups)
            {
                if (g.bonePattern == pattern)
                    return true;
            }
            return false;
        };

        auto addGroup = [&](SpringCategory cat, const std::string& name, const std::string& pattern)
        {
            if (mode == AutoSetupMode::Merge && hasGroupPattern(pattern))
                return;

            SpringBoneGroup grp;
            grp.name = name;
            grp.bonePattern = pattern;
            grp.includeChildren = true;
            grp.enabled = true;

            switch (cat)
            {
            case SpringCategory::Hair:
                grp.ApplyPreset(SpringBonePreset::Hair);
                break;
            case SpringCategory::SoftBody:
                grp.ApplyPreset(SpringBonePreset::SoftBody);
                break;
            case SpringCategory::TailOrEar:
                grp.ApplyPreset(SpringBonePreset::Hair);
                grp.stiffness = 45.0f;
                grp.gravity = 4.0f;
                break;
            case SpringCategory::Accessory:
            case SpringCategory::Cloth:
            default:
                grp.ApplyPreset(SpringBonePreset::Cloth);
                break;
            }

            outProfile.groups.push_back(std::move(grp));
            ++result.groupsAdded;
        };

        auto categoryLabel = [](SpringCategory cat) -> const char*
        {
            switch (cat)
            {
            case SpringCategory::Hair:      return "Hair";
            case SpringCategory::SoftBody:  return "SoftBody";
            case SpringCategory::TailOrEar: return "Appendage";
            case SpringCategory::Accessory: return "Accessory";
            case SpringCategory::Cloth:
            default:                        return "Cloth";
            }
        };

        for (const auto& [cat, roots] : rootsByCategory)
        {
            std::string wildcard = TryBuildCleanWildcardPattern(skel, roots);
            if (!wildcard.empty())
            {
                addGroup(cat, categoryLabel(cat), wildcard);
            }
            else
            {
                for (uint32_t idx : roots)
                {
                    const std::string& bName = skel.GetBoneName(idx);
                    addGroup(cat, std::string(categoryLabel(cat)) + " - " + bName, bName);
                }
            }
        }

        // Estimate character height for proportional body colliders
        float minY = 1e9f;
        float maxY = -1e9f;
        for (uint32_t i = 0; i < boneCount; ++i)
        {
            float y = modelMats[i][3].y;
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
        float charHeight = (maxY > minY + 0.2f) ? (maxY - minY) : 1.7f;

        auto hasCollider = [&](const std::string& name, const std::string& boneName) -> bool
        {
            for (const auto& c : outProfile.colliders)
            {
                if (c.name == name || c.boneName == boneName)
                    return true;
            }
            return false;
        };

        auto addSphere = [&](const char* name, int32_t boneIdx, const glm::vec3& localOffset, float radius)
        {
            if (boneIdx < 0 || static_cast<uint32_t>(boneIdx) >= boneCount)
                return;
            const std::string& bName = skel.GetBoneName(static_cast<uint32_t>(boneIdx));
            if (mode == AutoSetupMode::Merge && hasCollider(name, bName))
                return;

            SpringColliderConfig col;
            col.name = name;
            col.boneName = bName;
            col.type = SpringColliderType::Sphere;
            col.offset = localOffset;
            col.radius = radius;
            col.enabled = true;
            outProfile.colliders.push_back(std::move(col));
            ++result.collidersAdded;
        };

        auto addCapsule = [&](const char* name, int32_t startBoneIdx, int32_t endBoneIdx, float radius)
        {
            if (startBoneIdx < 0 || static_cast<uint32_t>(startBoneIdx) >= boneCount)
                return;
            if (endBoneIdx < 0 || static_cast<uint32_t>(endBoneIdx) >= boneCount)
                return;
            const std::string& bName = skel.GetBoneName(static_cast<uint32_t>(startBoneIdx));
            if (mode == AutoSetupMode::Merge && hasCollider(name, bName))
                return;

            glm::vec3 endModelPos = glm::vec3(modelMats[static_cast<uint32_t>(endBoneIdx)][3]);
            glm::mat4 invStart = glm::inverse(modelMats[static_cast<uint32_t>(startBoneIdx)]);
            glm::vec3 localEnd = glm::vec3(invStart * glm::vec4(endModelPos, 1.0f));
            if (glm::length(localEnd) < 0.01f)
                localEnd = glm::vec3(0.0f, radius * 2.0f, 0.0f);

            SpringColliderConfig col;
            col.name = name;
            col.boneName = bName;
            col.type = SpringColliderType::Capsule;
            col.offset = glm::vec3(0.0f);
            col.endOffset = localEnd;
            col.radius = radius;
            col.enabled = true;
            outProfile.colliders.push_back(std::move(col));
            ++result.collidersAdded;
        };

        const int32_t head       = hp.GetBoneIndex(HumanoidBone::Head);
        const int32_t neck       = hp.GetBoneIndex(HumanoidBone::Neck);
        const int32_t upperChest = hp.GetBoneIndex(HumanoidBone::UpperChest);
        const int32_t chest      = hp.GetBoneIndex(HumanoidBone::Chest);
        const int32_t spine      = hp.GetBoneIndex(HumanoidBone::Spine);
        const int32_t hips       = hp.GetBoneIndex(HumanoidBone::Hips);
        const int32_t lUpperArm  = hp.GetBoneIndex(HumanoidBone::LeftUpperArm);
        const int32_t lLowerArm  = hp.GetBoneIndex(HumanoidBone::LeftLowerArm);
        const int32_t lHand      = hp.GetBoneIndex(HumanoidBone::LeftHand);
        const int32_t rUpperArm  = hp.GetBoneIndex(HumanoidBone::RightUpperArm);
        const int32_t rLowerArm  = hp.GetBoneIndex(HumanoidBone::RightLowerArm);
        const int32_t rHand      = hp.GetBoneIndex(HumanoidBone::RightHand);
        const int32_t lThigh     = hp.GetBoneIndex(HumanoidBone::LeftUpperLeg);
        const int32_t lCalf      = hp.GetBoneIndex(HumanoidBone::LeftLowerLeg);
        const int32_t lFoot      = hp.GetBoneIndex(HumanoidBone::LeftFoot);
        const int32_t rThigh     = hp.GetBoneIndex(HumanoidBone::RightUpperLeg);
        const int32_t rCalf      = hp.GetBoneIndex(HumanoidBone::RightLowerLeg);
        const int32_t rFoot      = hp.GetBoneIndex(HumanoidBone::RightFoot);

        const float headRadius = charHeight * 0.062f;
        addSphere("Head", head, glm::vec3(0.0f, charHeight * 0.055f, 0.0f), headRadius);

        const int32_t torsoTop = (neck >= 0) ? neck : head;
        const int32_t torsoMid = (chest >= 0) ? chest : ((upperChest >= 0) ? upperChest : spine);
        addCapsule("Upper Torso", torsoMid, torsoTop, charHeight * 0.062f);
        addCapsule("Lower Torso", hips, torsoMid, charHeight * 0.058f);

        addCapsule("Left Upper Arm",  lUpperArm, lLowerArm, charHeight * 0.024f);
        addCapsule("Left Lower Arm",  lLowerArm, lHand,     charHeight * 0.020f);
        addCapsule("Right Upper Arm", rUpperArm, rLowerArm, charHeight * 0.024f);
        addCapsule("Right Lower Arm", rLowerArm, rHand,     charHeight * 0.020f);

        addCapsule("Left Thigh",  lThigh, lCalf, charHeight * 0.040f);
        addCapsule("Left Calf",   lCalf,  lFoot, charHeight * 0.030f);
        addCapsule("Right Thigh", rThigh, rCalf, charHeight * 0.040f);
        addCapsule("Right Calf",  rCalf,  rFoot, charHeight * 0.030f);

        if (result.groupsAdded > 0 || result.collidersAdded > 0)
            outProfile.enabled = true;

        return result;
    }

} // namespace RigAutoSetup

} // namespace rv
