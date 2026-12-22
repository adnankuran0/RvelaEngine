#include "editorpch.h"
#include "rvelapch.h"
#include "SkeletonSerializer.h"
#include "Core/Log.h"
#include <sstream>

using namespace rv;

namespace {

std::string ToJson(const glm::vec3& v)
{
    std::ostringstream ss;
    ss << v.x << ' ' << v.y << ' ' << v.z;
    return ss.str();
}

std::string ToJson(const glm::quat& q)
{
    std::ostringstream ss;
    ss << q.x << ' ' << q.y << ' ' << q.z << ' ' << q.w;
    return ss.str();
}

std::string ToJson(const glm::mat4& m)
{
    std::ostringstream ss;
    const float* p = &m[0][0];
    for (int i = 0; i < 16; ++i)
    {
        if (i > 0) ss << ' ';
        ss << p[i];
    }
    return ss.str();
}

glm::vec3 Vec3FromJson(const std::string& s)
{
    std::istringstream ss(s);
    glm::vec3 v;
    ss >> v.x >> v.y >> v.z;
    return v;
}

glm::quat QuatFromJson(const std::string& s)
{
    std::istringstream ss(s);
    float x, y, z, w;
    ss >> x >> y >> z >> w;
    return glm::quat(w, x, y, z);
}

glm::mat4 Mat4FromJson(const std::string& s)
{
    std::istringstream ss(s);
    glm::mat4 m;
    float* p = &m[0][0];
    for (int i = 0; i < 16; ++i)
        ss >> p[i];
    return m;
}

}

bool SkeletonSerializer::Save(const Ref<SkeletonAsset>& asset, const std::filesystem::path& path)
{
    if (!asset || !asset->IsValid())
    {
        LOG_ERROR("Invalid skeleton: {}", path.string());
        return false;
    }

    json j;
    json bones = json::array();
    for (uint32_t i = 0; i < asset->GetBoneCount(); ++i)
    {
        json b;
        b["name"] = asset->GetBoneName(i);
        b["parent"] = asset->GetParentIndex(i);
        b["bindPosition"] = ToJson(asset->GetBindPosition(i));
        b["bindRotation"] = ToJson(asset->GetBindRotation(i));
        b["bindScale"] = ToJson(asset->GetBindScale(i));
        b["inverseBindMatrix"] = ToJson(asset->GetInverseBindMatrix(i));
        bones.push_back(std::move(b));
    }
    j["bones"] = std::move(bones);

    const auto& humanoid = asset->GetHumanoidProfile();
    if (humanoid.GetMappedBoneCount() > 0)
    {
        json humanoidJson;
        humanoidJson["autoTPoseCalibration"] = humanoid.autoTPoseCalibration;
        json boneMapJson = json::object();
        for (size_t i = 0; i < HumanoidProfile::BoneCount; ++i)
        {
            int32_t boneIdx = humanoid.boneIndices[i];
            if (boneIdx >= 0)
            {
                auto hb = static_cast<HumanoidBone>(i);
                boneMapJson[HumanoidProfile::GetHumanoidBoneName(hb)] = boneIdx;
            }
        }
        humanoidJson["bones"] = std::move(boneMapJson);
        j["humanoid"] = std::move(humanoidJson);
    }

    const auto& springBones = asset->GetSpringBoneProfile();
    if (!springBones.IsEmpty())
    {
        json sbJson;
        sbJson["enabled"] = springBones.enabled;

        json groupsJson = json::array();
        for (const auto& grp : springBones.groups)
        {
            json jg;
            jg["name"] = grp.name;
            jg["bonePattern"] = grp.bonePattern;
            jg["enabled"] = grp.enabled;
            jg["includeChildren"] = grp.includeChildren;
            jg["stiffness"] = grp.stiffness;
            jg["tipStiffnessScale"] = grp.tipStiffnessScale;
            jg["damping"] = grp.damping;
            jg["inertia"] = grp.inertia;
            jg["gravity"] = grp.gravity;
            jg["maxAngleDeg"] = grp.maxAngleDeg;
            jg["collisionRadius"] = grp.collisionRadius;
            jg["tipLength"] = grp.tipLength;
            jg["allowStretch"] = grp.allowStretch;
            jg["maxStretch"] = grp.maxStretch;
            groupsJson.push_back(std::move(jg));
        }
        sbJson["groups"] = std::move(groupsJson);

        json collidersJson = json::array();
        for (const auto& col : springBones.colliders)
        {
            json jc;
            jc["name"] = col.name;
            jc["boneName"] = col.boneName;
            jc["type"] = (col.type == SpringColliderType::Capsule) ? "Capsule" : "Sphere";
            jc["offset"] = ToJson(col.offset);
            jc["endOffset"] = ToJson(col.endOffset);
            jc["radius"] = col.radius;
            jc["enabled"] = col.enabled;
            collidersJson.push_back(std::move(jc));
        }
        sbJson["colliders"] = std::move(collidersJson);

        j["springBones"] = std::move(sbJson);
    }

    std::ofstream file(path);
    if (!file)
    {
        LOG_ERROR("Cant open file: {}", path.string());
        return false;
    }

    file << j.dump(2);
    return true;
}

bool SkeletonSerializer::Load(const Ref<SkeletonAsset>& asset, const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file)
    {
        LOG_ERROR("Cant open file: {}", path.string());
        return false;
    }

    json j;
    try
    {
        j = json::parse(file);
    }
    catch (const json::exception&)
    {
        LOG_ERROR("Corrupt JSON in .rskeleton: {}", path.string());
        return false;
    }

    if (!j.contains("bones") || !j["bones"].is_array() || j["bones"].empty())
    {
        LOG_ERROR("Corrupted .rskeleton: {}", path.string());
        return false;
    }

    const auto& bones = j["bones"];

    asset->m_BoneNames.clear();
    asset->m_BoneNameToIndex.clear();
    asset->m_ParentIndices.clear();
    asset->m_BindPositions.clear();
    asset->m_BindRotations.clear();
    asset->m_BindScales.clear();
    asset->m_InverseBindMatrices.clear();
    asset->m_HumanoidProfile.Reset();
    asset->m_SpringBoneProfile.Reset();
    asset->m_SpringBoneProfileVersion++;

    int32_t index = 0;
    for (const auto& b : bones)
    {
        std::string name = b.value("name", std::string());
        int32_t parent = b.value("parent", -1);

        if (parent >= index)
        {
            LOG_ERROR("Parent index sorting is invalid: {} (bone {})", path.string(), name);
            return false;
        }

        if (!b.contains("bindPosition") || !b.contains("bindRotation") ||
            !b.contains("bindScale") || !b.contains("inverseBindMatrix"))
        {
            LOG_ERROR("Missing bone field(s): {} (bone {})", path.string(), name);
            return false;
        }

        asset->m_BoneNames.push_back(name);
        asset->m_BoneNameToIndex[name] = index;
        asset->m_ParentIndices.push_back(parent);
        asset->m_BindPositions.push_back(Vec3FromJson(b["bindPosition"].get<std::string>()));
        asset->m_BindRotations.push_back(QuatFromJson(b["bindRotation"].get<std::string>()));
        asset->m_BindScales.push_back(Vec3FromJson(b["bindScale"].get<std::string>()));
        asset->m_InverseBindMatrices.push_back(Mat4FromJson(b["inverseBindMatrix"].get<std::string>()));
        ++index;
    }

    if (!asset->IsValid())
        return false;

    if (j.contains("humanoid") && j["humanoid"].is_object())
    {
        const auto& humanoidJson = j["humanoid"];
        HumanoidProfile profile;
        profile.autoTPoseCalibration = humanoidJson.value("autoTPoseCalibration", true);

        if (humanoidJson.contains("bones") && humanoidJson["bones"].is_object())
        {
            const int32_t boneCount = static_cast<int32_t>(asset->GetBoneCount());
            for (const auto& [key, val] : humanoidJson["bones"].items())
            {
                HumanoidBone hb{};
                if (val.is_number_integer() && HumanoidProfile::TryParseHumanoidBoneName(key, hb))
                {
                    int32_t idx = val.get<int32_t>();
                    if (idx >= 0 && idx < boneCount)
                        profile.boneIndices[static_cast<size_t>(hb)] = idx;
                }
            }
        }
        profile.RecomputeValidity();
        if (!profile.isHumanoid)
        {
            HumanoidProfile detected = HumanoidProfile::AutoDetect(*asset);
            if (detected.isHumanoid)
            {
                for (size_t i = 0; i < HumanoidProfile::BoneCount; ++i)
                {
                    if (profile.boneIndices[i] < 0)
                        profile.boneIndices[i] = detected.boneIndices[i];
                }
                profile.RecomputeValidity();
            }
        }
        asset->SetHumanoidProfile(profile);
    }
    else
    {
        asset->SetHumanoidProfile(HumanoidProfile::AutoDetect(*asset));
    }

    if (j.contains("springBones") && j["springBones"].is_object())
    {
        const auto& sbJson = j["springBones"];
        SpringBoneProfile profile;
        profile.enabled = sbJson.value("enabled", true);

        if (sbJson.contains("groups") && sbJson["groups"].is_array())
        {
            for (const auto& jg : sbJson["groups"])
            {
                if (!jg.is_object())
                    continue;
                SpringBoneGroup grp;
                grp.name = jg.value("name", std::string("Spring Group"));
                grp.bonePattern = jg.value("bonePattern", std::string());
                grp.enabled = jg.value("enabled", true);
                grp.includeChildren = jg.value("includeChildren", true);
                grp.stiffness = jg.value("stiffness", 80.0f);
                grp.tipStiffnessScale = jg.value("tipStiffnessScale", 1.0f);
                grp.damping = jg.value("damping", 8.0f);
                grp.inertia = jg.value("inertia", 1.0f);
                grp.gravity = jg.value("gravity", 9.81f);
                grp.maxAngleDeg = jg.value("maxAngleDeg", 45.0f);
                grp.collisionRadius = jg.value("collisionRadius", 0.03f);
                grp.tipLength = jg.value("tipLength", 0.1f);
                grp.allowStretch = jg.value("allowStretch", false);
                grp.maxStretch = jg.value("maxStretch", 0.03f);
                profile.groups.push_back(std::move(grp));
            }
        }

        if (sbJson.contains("colliders") && sbJson["colliders"].is_array())
        {
            for (const auto& jc : sbJson["colliders"])
            {
                if (!jc.is_object())
                    continue;
                SpringColliderConfig col;
                col.name = jc.value("name", std::string("Collider"));
                col.boneName = jc.value("boneName", std::string());
                if (jc.contains("type"))
                {
                    if (jc["type"].is_string())
                        col.type = (jc["type"].get<std::string>() == "Capsule") ? SpringColliderType::Capsule : SpringColliderType::Sphere;
                    else if (jc["type"].is_number_integer())
                        col.type = static_cast<SpringColliderType>(jc["type"].get<int>());
                }
                if (jc.contains("offset") && jc["offset"].is_string())
                    col.offset = Vec3FromJson(jc["offset"].get<std::string>());
                if (jc.contains("endOffset") && jc["endOffset"].is_string())
                    col.endOffset = Vec3FromJson(jc["endOffset"].get<std::string>());
                col.radius = jc.value("radius", 0.1f);
                col.enabled = jc.value("enabled", true);
                profile.colliders.push_back(std::move(col));
            }
        }

        asset->SetSpringBoneProfile(profile);
    }
    else if (j.contains("jiggle") && j["jiggle"].is_object())
    {
        const auto& jiggleJson = j["jiggle"];
        SpringBoneProfile profile;
        profile.enabled = jiggleJson.value("enabled", true);

        if (jiggleJson.contains("bones") && jiggleJson["bones"].is_array())
        {
            for (const auto& jb : jiggleJson["bones"])
            {
                if (!jb.is_object())
                    continue;
                SpringBoneGroup grp;
                grp.bonePattern = jb.value("boneName", std::string());
                grp.name = grp.bonePattern.empty() ? std::string("Spring Group") : grp.bonePattern;
                grp.enabled = jb.value("enabled", true);
                grp.includeChildren = jb.value("includeChildren", true);
                grp.stiffness = jb.value("stiffness", 80.0f);
                grp.tipStiffnessScale = 1.0f;
                grp.damping = jb.value("damping", 8.0f);
                grp.inertia = jb.value("inertia", 1.0f);
                grp.gravity = jb.value("gravity", 9.81f);
                grp.maxAngleDeg = jb.value("maxAngleDeg", 45.0f);
                grp.collisionRadius = jb.value("collisionRadius", 0.03f);
                grp.tipLength = jb.value("tipLength", 0.1f);
                grp.allowStretch = jb.value("allowStretch", false);
                grp.maxStretch = jb.value("maxStretch", 0.03f);
                profile.groups.push_back(std::move(grp));
            }
        }

        if (jiggleJson.contains("colliders") && jiggleJson["colliders"].is_array())
        {
            for (const auto& jc : jiggleJson["colliders"])
            {
                if (!jc.is_object())
                    continue;
                SpringColliderConfig col;
                col.name = jc.value("name", std::string("Collider"));
                col.boneName = jc.value("boneName", std::string());
                if (jc.contains("type"))
                {
                    if (jc["type"].is_string())
                        col.type = (jc["type"].get<std::string>() == "Capsule") ? SpringColliderType::Capsule : SpringColliderType::Sphere;
                    else if (jc["type"].is_number_integer())
                        col.type = static_cast<SpringColliderType>(jc["type"].get<int>());
                }
                if (jc.contains("offset") && jc["offset"].is_string())
                    col.offset = Vec3FromJson(jc["offset"].get<std::string>());
                if (jc.contains("endOffset") && jc["endOffset"].is_string())
                    col.endOffset = Vec3FromJson(jc["endOffset"].get<std::string>());
                col.radius = jc.value("radius", 0.1f);
                col.enabled = jc.value("enabled", true);
                profile.colliders.push_back(std::move(col));
            }
        }

        asset->SetSpringBoneProfile(profile);
    }

    return true;
}