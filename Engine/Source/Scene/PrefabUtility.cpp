#include "rvelapch.h"
#include "Asset/AssetRegistry.h"
#include "Asset/AssetMeta.h"
#include "Core/Path.h"
#include "PrefabUtility.h"
#include "Scene.h"
#include "SceneSerializer.h"
#include "Entity.h"
#include "EntityUUID.h"
#include "Systems/TransformSystem.h"
#include "Physics/PhysicsSystem.h"
#include "Components/PrefabComponent.h"
#include "Components/SceneTreeComponent.h"
#include "Components/ScriptComponent.h"
#include "Components/TagComponent.h"
#include "Components/TransformComponent.h"
#include "Components/UUIDComponent.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/PrefabAsset.h"
#include "Core/Log.h"

namespace rv {

namespace
{
    AssetUUID ResolvePrefabUUID(const AssetUUID& prefabUUID, const nlohmann::json& overrides)
    {
        AssetUUID actualUUID = prefabUUID;
        AssetRegistry& reg = AssetManager::Get().GetRegistry();
        std::filesystem::path path = reg.GetPath(prefabUUID);

        if (!path.empty() && path.extension() != ".rprefab")
        {
            auto candidate = path;
            candidate.replace_extension(".rprefab");
            if (std::filesystem::exists(candidate))
            {
                AssetMeta candidateMeta = reg.GetOrCreateMeta(candidate);
                if (candidateMeta.uuid.IsValid())
                {
                    LOG_WARN("[PrefabUtility::Instantiate] Prefab UUID '{}' mapped to model file '{}'. Resolving to companion prefab '{}'",
                        prefabUUID.ToString(), path.string(), candidateMeta.uuid.ToString());
                    actualUUID = candidateMeta.uuid;
                }
            }
        }
        else if (path.empty() && overrides.is_array())
        {
            for (const auto& ov : overrides)
            {
                if (ov.contains("value") && ov["value"].is_string())
                {
                    std::string valStr = ov["value"].get<std::string>();
                    if (valStr.length() == 36 && valStr[8] == '-')
                    {
                        AssetUUID subUUID = AssetUUID::FromString(valStr);
                        AssetUUID healed = reg.FindPrefabByDependency(subUUID);
                        if (healed.IsValid())
                        {
                            LOG_WARN("[PrefabUtility::Instantiate] Auto-healed broken prefab reference '{}' -> '{}'",
                                prefabUUID.ToString(), healed.ToString());
                            actualUUID = healed;
                            break;
                        }
                    }
                }
            }
        }

        return actualUUID;
    }

    void ApplyOverridePatch(nlohmann::json& entitiesJson, const nlohmann::json& overrides)
    {
        if (!overrides.is_array() || overrides.empty())
            return;

        nlohmann::json sanitized = nlohmann::json::array();
        for (const auto& op : overrides)
        {
            if (!op.is_object())
                continue;

            std::string opType = op.value("op", "");
            std::string opPath = op.value("path", "");
            if (opType.empty() || opPath.empty())
                continue;

            try
            {
                nlohmann::json::json_pointer ptr(opPath);
                if (opType == "remove" && !entitiesJson.contains(ptr))
                    continue;

                if (opType == "replace" && !entitiesJson.contains(ptr))
                {
                    nlohmann::json opCopy = op;
                    opCopy["op"] = "add";
                    sanitized.push_back(opCopy);
                    continue;
                }
            }
            catch (...)
            {
            }

            sanitized.push_back(op);
        }

        if (sanitized.empty())
            return;

        try
        {
            entitiesJson = entitiesJson.patch(sanitized);
        }
        catch (const nlohmann::json::exception& e)
        {
            LOG_WARN("[PrefabUtility::Instantiate] Full patch failed ({}), applying operations individually", e.what());
            for (const auto& op : sanitized)
            {
                try
                {
                    entitiesJson = entitiesJson.patch(nlohmann::json::array({ op }));
                }
                catch (const nlohmann::json::exception& opErr)
                {
                    LOG_WARN("[PrefabUtility::Instantiate] Failed override op {}: {}", op.value("path", ""), opErr.what());
                }
            }
        }
    }
}

Entity PrefabUtility::Instantiate(
    Scene& scene,
    const AssetUUID& prefabUUID,
    const glm::vec3& position,
    const glm::quat& rotation,
    entt::entity parent,
    const nlohmann::json& overrides)
{
    scene.SetDirty(true);
    AssetUUID actualPrefabUUID = ResolvePrefabUUID(prefabUUID, overrides);

    Ref<PrefabAsset> prefab = AssetManager::Get().GetAsset<PrefabAsset>(actualPrefabUUID);
    if (!prefab || !prefab->IsValid())
    {
        LOG_ERROR("[PrefabUtility::Instantiate] Prefab not found: {}", prefabUUID.ToString());
        return Entity{};
    }

    nlohmann::json prefabJson;
    try
    {
        prefabJson = nlohmann::json::parse(prefab->GetJSON());
    }
    catch (const nlohmann::json::exception& e)
    {
        LOG_ERROR("[PrefabUtility::Instantiate] JSON parse error: {}", e.what());
        return Entity{};
    }

    if (!prefabJson.contains("Entities") || !prefabJson["Entities"].is_array() || prefabJson["Entities"].empty())
    {
        LOG_ERROR("[PrefabUtility::Instantiate] No Entities in prefab: {}", prefabUUID.ToString());
        return Entity{};
    }

    ApplyOverridePatch(prefabJson["Entities"], overrides);

    std::unordered_map<EntityUUID, entt::entity> oldToNewEntity;
    Entity rootEntity;

    for (auto& entityJson : prefabJson["Entities"])
    {
        Entity e = scene.CreateEntityRaw();
        entt::entity handle = e.GetHandle();

        EntityUUID oldUUID = entityJson.contains("UUID") ? entityJson["UUID"].get<EntityUUID>() : 0;
        EntityUUID newUUID = EntityUUIDGenerator::GeneratePersistent();
        e.GetComponent<UUIDComponent>().uuid = newUUID;
        scene.GetUUIDEntityMap()[newUUID] = handle;

        if (oldUUID != 0)
            oldToNewEntity[oldUUID] = handle;

        SceneSerializer::DeserializeEntityComponents(scene, handle, entityJson);

        if (!e.HasComponent<TagComponent>())
            e.AddComponent<TagComponent>("Entity");

        if (entityJson.contains("_isRoot") && entityJson["_isRoot"] == true)
            rootEntity = e;
    }

    auto& registry = scene.GetRegistry();
    entt::entity defaultParent = (parent != entt::null && registry.valid(parent)) ? parent : scene.GetRootEntity();

    for (auto& [oldUUID, handle] : oldToNewEntity)
    {
        auto& tree = scene.GetComponent<SceneTreeComponent>(handle);

        if (tree.parentUUID != 0 && oldToNewEntity.contains(tree.parentUUID))
        {
            scene.SetParentKeepLocal(handle, oldToNewEntity[tree.parentUUID]);
        }
        else
        {
            scene.SetParentKeepLocal(handle, defaultParent);
            if (rootEntity.GetHandle() == entt::null)
                rootEntity = Entity(handle, &scene);
        }
    }

    for (auto& [oldUUID, handle] : oldToNewEntity)
    {
        if (!scene.HasComponent<ScriptComponent>(handle))
            continue;

        auto& sc = scene.GetComponent<ScriptComponent>(handle);
        for (auto& conn : sc.signalConnections)
        {
            if (conn.sourceEntityUUID != 0 && oldToNewEntity.contains(conn.sourceEntityUUID))
            {
                entt::entity newSource = oldToNewEntity[conn.sourceEntityUUID];
                if (scene.HasComponent<UUIDComponent>(newSource))
                    conn.sourceEntityUUID = scene.GetComponent<UUIDComponent>(newSource).uuid;
            }
        }
    }

    if (rootEntity.GetHandle() != entt::null)
    {
        auto& tc = scene.GetComponent<TransformComponent>(rootEntity.GetHandle());
        tc.SetPosition(position);
        tc.SetRotation(rotation);
        tc.SetDirty();

        auto& pc = scene.AddComponent<PrefabComponent>(rootEntity.GetHandle(), actualPrefabUUID);
        if (overrides.is_array() && !overrides.empty())
            pc.SetOverrides(overrides);
    }

    scene.GetTransformSystem().Update();
    if (scene.GetState() == SceneState::PLAY && rootEntity.GetHandle() != entt::null)
        scene.GetPhysicsSystem().BuildBodiesForHierarchy(rootEntity.GetHandle());
    return rootEntity;
}

std::string PrefabUtility::GenerateUniqueName(Scene& scene, const std::string& originalName)
{
    std::string baseName = originalName;

    size_t lastSpace = baseName.find_last_of(' ');
    if (lastSpace != std::string::npos && lastSpace + 1 < baseName.size())
    {
        bool onlyDigits = true;
        for (size_t i = lastSpace + 1; i < baseName.size(); ++i)
        {
            if (!std::isdigit(static_cast<unsigned char>(baseName[i])))
            {
                onlyDigits = false;
                break;
            }
        }
        if (onlyDigits)
            baseName = baseName.substr(0, lastSpace);
    }

    std::unordered_set<std::string> existingNames;
    for (auto entity : scene.GetRegistry().view<TagComponent>())
        existingNames.insert(scene.GetRegistry().get<TagComponent>(entity).tag);

    int counter = 1;
    std::string candidateName = baseName + " " + std::to_string(counter);
    while (existingNames.count(candidateName) > 0)
    {
        counter++;
        candidateName = baseName + " " + std::to_string(counter);
    }

    return candidateName;
}

Entity PrefabUtility::CloneEntity(Scene& scene, entt::entity sourceHandle)
{
    if (sourceHandle == entt::null || !scene.GetRegistry().valid(sourceHandle))
        return Entity{};

    if (sourceHandle == scene.GetRootEntity())
        return Entity{};

    std::unordered_map<EntityUUID, EntityUUID> oldToNewUUID;
    std::vector<entt::entity> clonedEntities;

    auto cloneRecursive = [&scene, &oldToNewUUID, &clonedEntities](auto& self, entt::entity srcHandle, entt::entity parentHandle, bool isRoot) -> entt::entity
    {
        if (srcHandle == entt::null || !scene.GetRegistry().valid(srcHandle))
            return entt::null;

        nlohmann::json entityJson = SceneSerializer::SerializeEntity(scene, srcHandle, false);

        Entity newEntity = scene.CreateEntityRaw();
        entt::entity newHandle = newEntity.GetHandle();

        EntityUUID newUUID = EntityUUIDGenerator::GeneratePersistent();
        newEntity.GetComponent<UUIDComponent>().uuid = newUUID;
        scene.GetUUIDEntityMap()[newUUID] = newHandle;

        if (scene.HasComponent<UUIDComponent>(srcHandle))
            oldToNewUUID[scene.GetComponent<UUIDComponent>(srcHandle).uuid] = newUUID;
        clonedEntities.push_back(newHandle);

        SceneSerializer::DeserializeEntityComponents(scene, newHandle, entityJson);

        if (!scene.HasComponent<TagComponent>(newHandle))
            scene.AddComponent<TagComponent>(newHandle, "Entity");

        if (scene.HasComponent<PrefabComponent>(srcHandle))
            scene.AddComponent<PrefabComponent>(newHandle, scene.GetComponent<PrefabComponent>(srcHandle).GetPrefabID());

        if (isRoot)
        {
            std::string srcName = scene.GetComponent<TagComponent>(newHandle).tag;
            scene.GetComponent<TagComponent>(newHandle).tag = GenerateUniqueName(scene, srcName);
        }

        scene.SetParentKeepLocal(newHandle, parentHandle);

        if (scene.HasComponent<SceneTreeComponent>(srcHandle))
        {
            auto childrenCopy = scene.GetComponent<SceneTreeComponent>(srcHandle).children;
            for (entt::entity child : childrenCopy)
                self(self, child, newHandle, false);
        }

        return newHandle;
    };

    entt::entity parentHandle = scene.GetRootEntity();
    if (scene.HasComponent<SceneTreeComponent>(sourceHandle))
    {
        entt::entity p = scene.GetComponent<SceneTreeComponent>(sourceHandle).parent;
        if (p != entt::null && scene.GetRegistry().valid(p))
            parentHandle = p;
    }

    entt::entity cloned = cloneRecursive(cloneRecursive, sourceHandle, parentHandle, true);

    for (entt::entity handle : clonedEntities)
    {
        if (!scene.HasComponent<ScriptComponent>(handle))
            continue;

        auto& sc = scene.GetComponent<ScriptComponent>(handle);
        for (auto& conn : sc.signalConnections)
        {
            if (conn.sourceEntityUUID != 0 && oldToNewUUID.contains(conn.sourceEntityUUID))
                conn.sourceEntityUUID = oldToNewUUID[conn.sourceEntityUUID];
        }
    }

    return Entity(cloned, &scene);
}

nlohmann::json PrefabUtility::ComputeOverrides(Scene& scene, entt::entity rootEntity)
{
    if (rootEntity == entt::null || !scene.GetRegistry().valid(rootEntity))
        return nlohmann::json::array();

    if (!scene.HasComponent<PrefabComponent>(rootEntity))
        return nlohmann::json::array();

    AssetUUID prefabUUID = scene.GetComponent<PrefabComponent>(rootEntity).GetPrefabID();
    if (!prefabUUID.IsValid())
        return nlohmann::json::array();

    Ref<PrefabAsset> asset = AssetManager::Get().GetAsset<PrefabAsset>(prefabUUID);
    if (!asset || !asset->IsValid())
        return nlohmann::json::array();

    nlohmann::json basePrefabJson;
    try
    {
        basePrefabJson = nlohmann::json::parse(asset->GetJSON());
    }
    catch (...)
    {
        return nlohmann::json::array();
    }

    if (!basePrefabJson.contains("Entities") || !basePrefabJson["Entities"].is_array() || basePrefabJson["Entities"].empty())
        return nlohmann::json::array();

    std::vector<entt::entity> hierarchy;
    std::function<void(entt::entity)> collectDFS = [&](entt::entity curr)
    {
        if (curr == entt::null || !scene.GetRegistry().valid(curr))
            return;
        hierarchy.push_back(curr);
        if (scene.HasComponent<SceneTreeComponent>(curr))
        {
            for (auto child : scene.GetComponent<SceneTreeComponent>(curr).children)
                collectDFS(child);
        }
    };
    collectDFS(rootEntity);

    nlohmann::json currentEntities = nlohmann::json::array();
    for (size_t i = 0; i < hierarchy.size(); ++i)
    {
        nlohmann::json ej = SceneSerializer::SerializeEntity(scene, hierarchy[i], false);
        if (i == 0)
            ej["_isRoot"] = true;
        currentEntities.push_back(ej);
    }

    nlohmann::json baseEntities = basePrefabJson["Entities"];

    auto cleanEntity = [](nlohmann::json& ent, bool isRoot)
    {
        ent.erase("UUID");
        ent.erase("ParentUUID");
        ent.erase("_isRoot");
        if (isRoot)
        {
            ent.erase("Transform");
            ent.erase("Tag");
        }
        else if (ent.contains("Transform"))
        {
            ent["Transform"].erase("lockScaleRatio");
        }
    };

    for (size_t i = 0; i < baseEntities.size(); ++i)
        cleanEntity(baseEntities[i], i == 0);

    for (size_t i = 0; i < currentEntities.size(); ++i)
        cleanEntity(currentEntities[i], i == 0);

    try
    {
        nlohmann::json diff = nlohmann::json::diff(baseEntities, currentEntities);
        return diff.is_array() ? diff : nlohmann::json::array();
    }
    catch (...)
    {
        return nlohmann::json::array();
    }
}

bool PrefabUtility::ApplyOverrides(Scene& scene, entt::entity rootEntity, const nlohmann::json& overrides)
{
    if (overrides.empty() || !overrides.is_array())
        return false;

    if (rootEntity == entt::null || !scene.GetRegistry().valid(rootEntity))
        return false;

    if (!scene.HasComponent<PrefabComponent>(rootEntity))
        return false;

    AssetUUID prefabUUID = scene.GetComponent<PrefabComponent>(rootEntity).GetPrefabID();
    if (!prefabUUID.IsValid())
        return false;

    glm::vec3 pos(0.0f);
    glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 scale(1.0f);
    if (scene.HasComponent<TransformComponent>(rootEntity))
    {
        auto& tc = scene.GetComponent<TransformComponent>(rootEntity);
        pos = tc.GetPosition();
        rot = tc.GetRotation();
        scale = tc.GetScale();
    }

    entt::entity parentEntity = entt::null;
    if (scene.HasComponent<SceneTreeComponent>(rootEntity))
        parentEntity = scene.GetComponent<SceneTreeComponent>(rootEntity).parent;

    std::string tag;
    if (scene.HasComponent<TagComponent>(rootEntity))
        tag = scene.GetComponent<TagComponent>(rootEntity).tag;

    scene.DestroyEntity(rootEntity);

    Entity newInst = Instantiate(scene, prefabUUID, pos, rot, parentEntity, overrides);
    if (newInst.GetHandle() != entt::null)
    {
        if (scene.HasComponent<TransformComponent>(newInst.GetHandle()))
        {
            auto& tc = scene.GetComponent<TransformComponent>(newInst.GetHandle());
            tc.SetScale(scale);
            tc.SetDirty();
        }
        if (!tag.empty() && scene.HasComponent<TagComponent>(newInst.GetHandle()))
            scene.GetComponent<TagComponent>(newInst.GetHandle()).tag = tag;
        return true;
    }
    return false;
}

}
