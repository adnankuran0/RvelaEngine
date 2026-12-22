#include "rvelapch.h"
#include "SkeletonLoader.h"
#include "Asset/Types/SkeletonAsset.h"
#include "Core/Log.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include "Asset/AssetMeta.h"

using namespace rv;
using json = nlohmann::json;

namespace {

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

Ref<Asset> SkeletonLoader::ParseSkeleton(const json& j, const AssetMeta& meta, const std::string& debugPath)
{
    if (!j.contains("bones") || !j["bones"].is_array() || j["bones"].empty())
    {
        LOG_ERROR("Corrupted .rskeleton (empty bones): {}", debugPath);
        return nullptr;
    }

    auto asset = CreateRef<SkeletonAsset>(meta.uuid);
    const auto& bones = j["bones"];

    asset->m_BoneNames.reserve(bones.size());
    asset->m_ParentIndices.reserve(bones.size());
    asset->m_BindPositions.reserve(bones.size());
    asset->m_BindRotations.reserve(bones.size());
    asset->m_BindScales.reserve(bones.size());
    asset->m_InverseBindMatrices.reserve(bones.size());

    int32_t index = 0;
    for (const auto& b : bones)
    {
        std::string name = b.value("name", std::string());
        int32_t parent = b.value("parent", -1);

        if (parent >= index)
        {
            LOG_ERROR("Corrupted skeleton asset, parent index sorting is invalid: {} (bone {})",
                debugPath, name);
            return nullptr;
        }

        if (!b.contains("bindPosition") || !b.contains("bindRotation") ||
            !b.contains("bindScale") || !b.contains("inverseBindMatrix"))
        {
            LOG_ERROR("Corrupted skeleton asset, missing bone field(s): {} (bone {})",
                debugPath, name);
            return nullptr;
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
        return nullptr;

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

    return asset;
}

Ref<Asset> SkeletonLoader::Load(const std::filesystem::path& assetPath, const AssetMeta& meta)
{
    std::ifstream file(assetPath);
    if (!file)
    {
        LOG_ERROR("Cannot open: {}", assetPath.string());
        return nullptr;
    }

    json j;
    try
    {
        j = json::parse(file);
    }
    catch (const json::exception& e)
    {
        LOG_ERROR("JSON error in {}: {}", assetPath.string(), e.what());
        return nullptr;
    }

    return ParseSkeleton(j, meta, assetPath.string());
}

Ref<Asset> SkeletonLoader::LoadFromMemory(const uint8_t* data, size_t size, const AssetMeta& meta)
{
    if (!data || size == 0)
    {
        LOG_ERROR("SkeletonLoader::LoadFromMemory: empty data for UUID: {}", meta.uuid.ToString());
        return nullptr;
    }

    json j;
    try
    {
        j = json::parse(reinterpret_cast<const char*>(data), reinterpret_cast<const char*>(data + size));
    }
    catch (const json::exception& e)
    {
        LOG_ERROR("JSON error in skeleton memory buffer {}: {}", meta.uuid.ToString(), e.what());
        return nullptr;
    }

    return ParseSkeleton(j, meta, meta.uuid.ToString());
}
