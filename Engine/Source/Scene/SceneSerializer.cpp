#include "rvelapch.h"
#include "Asset/AssetRegistry.h"
#include "Scene/Environment.h"
#include "SceneSerializer.h"
#include "PrefabUtility.h"
#include "Entity.h"
#include "Components.h"
#include "Components/AutoloadComponent.h"
#include "Components/VisibilityRangeComponent.h"
#include "Core/VFS.h"
#include "Core/Log.h"
#include "Asset/AssetManager.h"

namespace rv {

namespace
{
    AssetUUID ParsePrefabUUID(const json& entityJson)
    {
        if (entityJson["Prefab"].is_string())
            return AssetUUID::FromString(entityJson["Prefab"].get<std::string>());
        if (entityJson["Prefab"].is_object())
            return AssetUUID::FromString(entityJson["Prefab"].value("uuid", ""));
        return AssetUUID::Invalid();
    }

    json ParsePrefabOverrides(const json& entityJson)
    {
        json overrides = entityJson.value("Overrides", json::array());
        if (overrides.empty() && entityJson["Prefab"].is_object() && entityJson["Prefab"].contains("overrides"))
            overrides = entityJson["Prefab"]["overrides"];
        return overrides;
    }

    AssetUUID TryHealPrefabUUID(const AssetUUID& prefabUUID, const json& entityJson, const json& overrides)
    {
        AssetRegistry& reg = AssetManager::Get().GetRegistry();
        if (reg.Exists(prefabUUID))
            return prefabUUID;

        AssetUUID healedUUID = AssetUUID::Invalid();
        if (entityJson.contains("Tag") && entityJson["Tag"].contains("tag"))
            healedUUID = reg.FindPrefabByName(entityJson["Tag"]["tag"].get<std::string>());

        if (!healedUUID.IsValid() && overrides.is_array())
        {
            for (const auto& ov : overrides)
            {
                if (ov.contains("value") && ov["value"].is_string())
                {
                    std::string valStr = ov["value"].get<std::string>();
                    if (valStr.length() == 36 && valStr[8] == '-')
                    {
                        healedUUID = reg.FindPrefabByDependency(AssetUUID::FromString(valStr));
                        if (healedUUID.IsValid())
                            break;
                    }
                }
            }
        }

        if (healedUUID.IsValid())
        {
            LOG_WARN("[SceneSerializer::DeserializeScene] Auto-healed broken prefab reference '{}' -> '{}'",
                prefabUUID.ToString(), healedUUID.ToString());
            return healedUUID;
        }

        return prefabUUID;
    }

    entt::entity DeserializePrefabInstance(
        Scene& scene,
        const json& entityJson,
        std::unordered_map<EntityUUID, entt::entity>& uuidToEntity)
    {
        AssetUUID prefabUUID = ParsePrefabUUID(entityJson);
        json overrides = ParsePrefabOverrides(entityJson);

        glm::vec3 pos(0.0f);
        glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
        if (entityJson.contains("Transform"))
        {
            TransformComponent tempTC;
            tempTC.Deserialize(entityJson["Transform"]);
            pos = tempTC.GetPosition();
            rot = tempTC.GetRotation();
        }

        AssetUUID resolvedUUID = TryHealPrefabUUID(prefabUUID, entityJson, overrides);
        if (resolvedUUID != prefabUUID)
        {
            prefabUUID = resolvedUUID;
            scene.SetDirty(true);
        }

        Entity instance = scene.Instantiate(prefabUUID, pos, rot, entt::null, overrides);
        if (instance.GetHandle() != entt::null)
        {
            if (entityJson.contains("Tag"))
            {
                if (scene.HasComponent<TagComponent>(instance))
                    scene.GetComponent<TagComponent>(instance).Deserialize(entityJson["Tag"]);
                else
                    scene.AddComponent<TagComponent>(instance).Deserialize(entityJson["Tag"]);
            }

            if (entityJson.contains("Transform"))
                scene.GetComponent<TransformComponent>(instance).Deserialize(entityJson["Transform"]);

            if (entityJson.contains("UUID"))
            {
                EntityUUID savedUUID = entityJson["UUID"].get<EntityUUID>();
                auto& uuidComp = scene.GetComponent<UUIDComponent>(instance);
                if (uuidComp.uuid != savedUUID)
                    scene.GetUUIDEntityMap().erase(uuidComp.uuid);
                uuidComp.uuid = savedUUID;
                uuidToEntity[savedUUID] = instance.GetHandle();
                scene.GetUUIDEntityMap()[savedUUID] = instance.GetHandle();
            }

            scene.GetComponent<SceneTreeComponent>(instance).parentUUID =
                entityJson.value("ParentUUID", static_cast<EntityUUID>(0));

            return instance.GetHandle();
        }

        LOG_ERROR("[SceneSerializer::DeserializeScene] Prefab '{}' failed to instantiate. Creating fallback placeholder.", prefabUUID.ToString());
        Entity fallback = scene.CreateEntityRaw();
        entt::entity handle = fallback.GetHandle();

        if (entityJson.contains("UUID"))
        {
            auto& uuidComp = scene.GetComponent<UUIDComponent>(handle);
            uuidComp.Deserialize(entityJson["UUID"]);
            uuidToEntity[uuidComp.uuid] = handle;
            scene.GetUUIDEntityMap()[uuidComp.uuid] = handle;
        }

        if (entityJson.contains("Tag"))
            scene.AddComponent<TagComponent>(handle).Deserialize(entityJson["Tag"]);
        else
            scene.AddComponent<TagComponent>(handle, "Missing Prefab");

        if (entityJson.contains("Transform"))
            scene.GetComponent<TransformComponent>(handle).Deserialize(entityJson["Transform"]);

        scene.AddComponent<PrefabComponent>(handle, prefabUUID, overrides);
        scene.GetComponent<SceneTreeComponent>(handle).parentUUID =
            entityJson.value("ParentUUID", static_cast<EntityUUID>(0));

        return handle;
    }
}

void SceneSerializer::CollectChildrenRecursively(Scene& scene, entt::entity e, std::unordered_set<entt::entity>& out)
{
    out.insert(e);
    if (scene.HasComponent<SceneTreeComponent>(e))
    {
        for (auto child : scene.GetComponent<SceneTreeComponent>(e).children)
            CollectChildrenRecursively(scene, child, out);
    }
}

void SceneSerializer::SerializeHierarchyRecursively(
    Scene& scene,
    entt::entity current,
    json& outEntitiesArray,
    const std::unordered_set<entt::entity>& prefabChildren)
{
    if (current == entt::null || !scene.GetRegistry().valid(current))
        return;

    if (current != scene.GetRootEntity())
    {
        if (prefabChildren.count(current) == 0 && !scene.IsAutoloadEntity(current))
            outEntitiesArray.push_back(SerializeEntity(scene, current));
    }

    if (scene.HasComponent<SceneTreeComponent>(current))
    {
        const auto& children = scene.GetComponent<SceneTreeComponent>(current).children;
        for (entt::entity child : children)
            SerializeHierarchyRecursively(scene, child, outEntitiesArray, prefabChildren);
    }
}

json SceneSerializer::SerializeScene(Scene& scene)
{
    json sceneJson;
    sceneJson["Environment"] = scene.GetEnvironment().Serialize();
    sceneJson["Entities"] = json::array();

    std::unordered_set<entt::entity> prefabChildren;
    for (auto e : scene.GetRegistry().view<PrefabComponent>())
    {
        if (scene.HasComponent<SceneTreeComponent>(e))
        {
            for (auto child : scene.GetComponent<SceneTreeComponent>(e).children)
                CollectChildrenRecursively(scene, child, prefabChildren);
        }
    }

    entt::entity root = scene.GetRootEntity();
    SerializeHierarchyRecursively(scene, root, sceneJson["Entities"], prefabChildren);

    auto allEntitiesView = scene.GetRegistry().view<UUIDComponent, SceneTreeComponent>();
    for (auto e : allEntitiesView)
    {
        if (e == root || prefabChildren.count(e) || scene.IsAutoloadEntity(e))
            continue;

        EntityUUID uuid = scene.GetComponent<UUIDComponent>(e).uuid;
        bool alreadySaved = false;
        for (const auto& saved : sceneJson["Entities"])
        {
            if (saved.contains("UUID") && saved["UUID"] == uuid)
            {
                alreadySaved = true;
                break;
            }
        }

        if (!alreadySaved)
            sceneJson["Entities"].push_back(SerializeEntity(scene, e));
    }

    return sceneJson;
}

void SceneSerializer::SaveScene(Scene& scene, const std::string& path)
{
    scene.SetPath(path);
    std::filesystem::path p(path);
    if (scene.GetName().empty() || scene.GetName() == "Untitled" || scene.GetName() == "NewScene" || scene.GetName() == "EmptyScene")
        scene.SetName(p.stem().string());

    json sceneJson = SerializeScene(scene);
    std::ofstream ofs(path);
    ofs << sceneJson.dump(4);
    scene.SetDirty(false);
}

void SceneSerializer::DeserializeScene(Scene& scene, const json& j)
{
    struct LoadingScope
    {
        Scene& s;
        explicit LoadingScope(Scene& sc) : s(sc) { s.isLoading = true; }
        ~LoadingScope() { s.isLoading = false; }
    } scope(scene);

    if (j.contains("Environment"))
        scene.GetEnvironment().Deserialize(j["Environment"]);

    if (!j.contains("Entities") || !j["Entities"].is_array())
        return;

    std::unordered_map<EntityUUID, entt::entity> uuidToEntity;
    std::vector<entt::entity> loadedEntities;

    entt::entity rootHandle = scene.GetRootEntity();
    uuidToEntity[scene.GetComponent<UUIDComponent>(rootHandle).uuid] = rootHandle;

    for (const auto& entityJson : j["Entities"])
    {
        if (entityJson.contains("Prefab"))
        {
            loadedEntities.push_back(DeserializePrefabInstance(scene, entityJson, uuidToEntity));
            continue;
        }

        Entity e = scene.CreateEntityRaw();
        entt::entity handle = e.GetHandle();

        if (entityJson.contains("UUID"))
        {
            auto& uuidComp = scene.GetComponent<UUIDComponent>(handle);
            uuidComp.Deserialize(entityJson["UUID"]);
            if (scene.GetUUIDEntityMap().find(uuidComp.uuid) != scene.GetUUIDEntityMap().end())
            {
                LOG_WARN("Duplicate Entity UUID {} found during deserialization for entity '{}'. Generating new UUID.",
                    uuidComp.uuid, entityJson.value("Tag", json::object()).value("tag", "Unnamed"));
                uuidComp.uuid = EntityUUIDGenerator::GeneratePersistent();
            }
            uuidToEntity[uuidComp.uuid] = handle;
            scene.GetUUIDEntityMap()[uuidComp.uuid] = handle;
        }

        DeserializeEntityComponents(scene, handle, entityJson);

        if (!scene.HasComponent<TagComponent>(handle))
            scene.AddComponent<TagComponent>(handle, "Entity");

        loadedEntities.push_back(handle);
    }

    for (entt::entity entity : loadedEntities)
    {
        if (entity == rootHandle)
            continue;

        auto& tree = scene.GetComponent<SceneTreeComponent>(entity);
        if (tree.parentUUID != 0 && uuidToEntity.find(tree.parentUUID) != uuidToEntity.end())
            scene.SetParentKeepLocal(entity, uuidToEntity[tree.parentUUID]);
        else
            scene.SetParentKeepLocal(entity, rootHandle);
    }

    scene.PropagateActiveState(rootHandle, true);
    scene.SetDirty(false);
}

bool SceneSerializer::LoadScene(Scene& scene, const std::string& path)
{
    json j;
    if (VFS::Get().IsMounted())
    {
        std::string content;
        if (!VFS::Get().ReadTextFile(path, content) && path.rfind("Assets/", 0) != 0)
            VFS::Get().ReadTextFile("Assets/" + path, content);

        if (!content.empty())
        {
            try
            {
                j = json::parse(content);
            }
            catch (const std::exception& e)
            {
                LOG_ERROR("JSON parse error in {}: {}", path, e.what());
                return false;
            }
        }
    }

    if (j.is_null())
    {
        std::ifstream stream(path);
        if (!stream.is_open())
        {
            LOG_ERROR("Scene file could not be opened: {}", path);
            return false;
        }

        try
        {
            stream >> j;
        }
        catch (const std::exception& e)
        {
            LOG_ERROR("JSON parse error in {}: {}", path, e.what());
            return false;
        }
    }

    if (!j.is_object() || !j.contains("Entities") || !j["Entities"].is_array())
    {
        LOG_ERROR("Invalid scene data (expected an Entities array): {}", path);
        return false;
    }

    try
    {
        DeserializeScene(scene, j);
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Scene deserialization error in {}: {}", path, e.what());
        return false;
    }

    scene.SetPath(path);
    scene.SetDirty(false);
    return true;
}

json SceneSerializer::SerializeEntity(Scene& scene, entt::entity e, bool serializePrefabAsInstance)
{
    json j;

    if (serializePrefabAsInstance && scene.HasComponent<PrefabComponent>(e))
    {
        j["Prefab"] = scene.GetComponent<PrefabComponent>(e).GetPrefabID().ToString();
        j["UUID"] = scene.GetComponent<UUIDComponent>(e).Serialize();
        if (scene.HasComponent<TagComponent>(e))
            j["Tag"] = scene.GetComponent<TagComponent>(e).Serialize();
        j["Transform"] = scene.GetComponent<TransformComponent>(e).Serialize();

        if (scene.HasComponent<SceneTreeComponent>(e))
        {
            auto& tree = scene.GetComponent<SceneTreeComponent>(e);
            entt::entity parent = tree.parent;
            j["ParentUUID"] = (parent != entt::null && parent != scene.GetRootEntity())
                ? scene.GetComponent<UUIDComponent>(parent).uuid
                : 0;
            j["IsActive"] = tree.isSelfActive;
        }

        json diff = PrefabUtility::ComputeOverrides(scene, e);
        if (diff.is_array() && !diff.empty())
            j["Overrides"] = diff;
        else if (scene.GetComponent<PrefabComponent>(e).HasOverrides())
            j["Overrides"] = scene.GetComponent<PrefabComponent>(e).GetOverrides();

        return j;
    }

    if (scene.HasComponent<UUIDComponent>(e))
        j["UUID"] = scene.GetComponent<UUIDComponent>(e).Serialize();
    if (scene.HasComponent<TagComponent>(e))
        j["Tag"] = scene.GetComponent<TagComponent>(e).Serialize();
    if (scene.HasComponent<TransformComponent>(e))
        j["Transform"] = scene.GetComponent<TransformComponent>(e).Serialize();

    if (scene.HasComponent<SceneTreeComponent>(e))
    {
        auto& tree = scene.GetComponent<SceneTreeComponent>(e);
        entt::entity parent = tree.parent;
        j["ParentUUID"] = (parent != entt::null && parent != scene.GetRootEntity())
            ? scene.GetComponent<UUIDComponent>(parent).uuid
            : 0;
        j["IsActive"] = tree.isSelfActive;
    }

    if (scene.HasComponent<MaterialComponent>(e))
        j["Material"] = scene.GetComponent<MaterialComponent>(e).Serialize();
    if (scene.HasComponent<MeshComponent>(e))
        j["Mesh"] = scene.GetComponent<MeshComponent>(e).Serialize();
    if (scene.HasComponent<MeshRendererComponent>(e))
        j["MeshRendererComponent"] = scene.GetComponent<MeshRendererComponent>(e).Serialize();
    if (scene.HasComponent<VisibilityRangeComponent>(e))
        j["VisibilityRangeComponent"] = scene.GetComponent<VisibilityRangeComponent>(e).Serialize();

    if (scene.HasComponent<PointLightComponent>(e))
        j["PointLight"] = scene.GetComponent<PointLightComponent>(e).Serialize();
    if (scene.HasComponent<DirectionalLightComponent>(e))
        j["DirectionalLight"] = scene.GetComponent<DirectionalLightComponent>(e).Serialize();
    if (scene.HasComponent<SpotLightComponent>(e))
        j["SpotLight"] = scene.GetComponent<SpotLightComponent>(e).Serialize();
    if (scene.HasComponent<CameraComponent>(e))
        j["CameraComponent"] = scene.GetComponent<CameraComponent>(e).Serialize();

    if (scene.HasComponent<ScriptComponent>(e))
        j["ScriptComponent"] = scene.GetComponent<ScriptComponent>(e).Serialize();

    if (scene.HasComponent<RigidbodyComponent>(e))
        j["RigidbodyComponent"] = scene.GetComponent<RigidbodyComponent>(e).Serialize();
    if (scene.HasComponent<CharacterBodyComponent>(e))
        j["CharacterBodyComponent"] = scene.GetComponent<CharacterBodyComponent>(e).Serialize();
    if (scene.HasComponent<PhysicsConstraintComponent>(e))
        j["PhysicsConstraintComponent"] = scene.GetComponent<PhysicsConstraintComponent>(e).Serialize();
    if (scene.HasComponent<BoxColliderComponent>(e))
        j["BoxColliderComponent"] = scene.GetComponent<BoxColliderComponent>(e).Serialize();
    if (scene.HasComponent<SphereColliderComponent>(e))
        j["SphereColliderComponent"] = scene.GetComponent<SphereColliderComponent>(e).Serialize();
    if (scene.HasComponent<CapsuleColliderComponent>(e))
        j["CapsuleColliderComponent"] = scene.GetComponent<CapsuleColliderComponent>(e).Serialize();
    if (scene.HasComponent<CylinderColliderComponent>(e))
        j["CylinderColliderComponent"] = scene.GetComponent<CylinderColliderComponent>(e).Serialize();
    if (scene.HasComponent<MeshColliderComponent>(e))
        j["MeshColliderComponent"] = scene.GetComponent<MeshColliderComponent>(e).Serialize();
    if (scene.HasComponent<ConvexHullColliderComponent>(e))
        j["ConvexHullColliderComponent"] = scene.GetComponent<ConvexHullColliderComponent>(e).Serialize();

    if (scene.HasComponent<NavMeshSurfaceComponent>(e))
        j["NavMeshSurfaceComponent"] = scene.GetComponent<NavMeshSurfaceComponent>(e).Serialize();
    if (scene.HasComponent<NavMeshAgentComponent>(e))
        j["NavMeshAgentComponent"] = scene.GetComponent<NavMeshAgentComponent>(e).Serialize();
    if (scene.HasComponent<NavMeshObstacleComponent>(e))
        j["NavMeshObstacleComponent"] = scene.GetComponent<NavMeshObstacleComponent>(e).Serialize();

    if (scene.HasComponent<AudioEmitterComponent>(e))
        j["AudioEmitterComponent"] = scene.GetComponent<AudioEmitterComponent>(e).Serialize();
    if (scene.HasComponent<ParticleEmitterComponent>(e))
        j["ParticleEmitterComponent"] = scene.GetComponent<ParticleEmitterComponent>(e).Serialize();
    if (scene.HasComponent<DecalComponent>(e))
        j["DecalComponent"] = scene.GetComponent<DecalComponent>(e).Serialize();
    if (scene.HasComponent<ReflectionProbeComponent>(e))
        j["ReflectionProbeComponent"] = scene.GetComponent<ReflectionProbeComponent>(e).Serialize();
    if (scene.HasComponent<TerrainComponent>(e))
        j["TerrainComponent"] = scene.GetComponent<TerrainComponent>(e).Serialize();
    if (scene.HasComponent<TerrainColliderComponent>(e))
        j["TerrainColliderComponent"] = scene.GetComponent<TerrainColliderComponent>(e).Serialize();

    if (scene.HasComponent<AnimatorComponent>(e))
        j["AnimatorComponent"] = scene.GetComponent<AnimatorComponent>(e).Serialize();
    if (scene.HasComponent<SkeletalMeshComponent>(e))
        j["SkeletalMeshComponent"] = scene.GetComponent<SkeletalMeshComponent>(e).Serialize();
    if (scene.HasComponent<SkeletalMeshRendererComponent>(e))
        j["SkeletalMeshRendererComponent"] = scene.GetComponent<SkeletalMeshRendererComponent>(e).Serialize();
    if (scene.HasComponent<SkeletonComponent>(e))
        j["SkeletonComponent"] = scene.GetComponent<SkeletonComponent>(e).Serialize();
    if (scene.HasComponent<BlendShapeComponent>(e))
        j["BlendShapeComponent"] = scene.GetComponent<BlendShapeComponent>(e).Serialize();
    if (scene.HasComponent<SpringBoneComponent>(e))
        j["SpringBoneComponent"] = scene.GetComponent<SpringBoneComponent>(e).Serialize();
    if (scene.HasComponent<IKComponent>(e))
        j["IKComponent"] = scene.GetComponent<IKComponent>(e).Serialize();
    if (scene.HasComponent<BoneAttachmentComponent>(e))
        j["BoneAttachmentComponent"] = scene.GetComponent<BoneAttachmentComponent>(e).Serialize();

    if (scene.HasComponent<UICanvasComponent>(e))
        j["UICanvasComponent"] = scene.GetComponent<UICanvasComponent>(e).Serialize();
    if (scene.HasComponent<RectTransformComponent>(e))
        j["RectTransformComponent"] = scene.GetComponent<RectTransformComponent>(e).Serialize();
    if (scene.HasComponent<UIImageComponent>(e))
        j["UIImageComponent"] = scene.GetComponent<UIImageComponent>(e).Serialize();
    if (scene.HasComponent<UITextComponent>(e))
        j["UITextComponent"] = scene.GetComponent<UITextComponent>(e).Serialize();
    if (scene.HasComponent<UIButtonComponent>(e))
        j["UIButtonComponent"] = scene.GetComponent<UIButtonComponent>(e).Serialize();
    if (scene.HasComponent<UISliderComponent>(e))
        j["UISliderComponent"] = scene.GetComponent<UISliderComponent>(e).Serialize();
    if (scene.HasComponent<UIProgressBarComponent>(e))
        j["UIProgressBarComponent"] = scene.GetComponent<UIProgressBarComponent>(e).Serialize();
    if (scene.HasComponent<UICheckboxComponent>(e))
        j["UICheckboxComponent"] = scene.GetComponent<UICheckboxComponent>(e).Serialize();
    if (scene.HasComponent<UIPanelComponent>(e))
        j["UIPanelComponent"] = scene.GetComponent<UIPanelComponent>(e).Serialize();
    if (scene.HasComponent<UILayoutGroupComponent>(e))
        j["UILayoutGroupComponent"] = scene.GetComponent<UILayoutGroupComponent>(e).Serialize();
    if (scene.HasComponent<UITextInputComponent>(e))
        j["UITextInputComponent"] = scene.GetComponent<UITextInputComponent>(e).Serialize();
    if (scene.HasComponent<UIScrollRectComponent>(e))
        j["UIScrollRectComponent"] = scene.GetComponent<UIScrollRectComponent>(e).Serialize();
    if (scene.HasComponent<UITabContainerComponent>(e))
        j["UITabContainerComponent"] = scene.GetComponent<UITabContainerComponent>(e).Serialize();

    return j;
}

void SceneSerializer::DeserializeEntityComponents(Scene& scene, entt::entity handle, const json& entityJson)
{
    if (entityJson.contains("Tag"))
        scene.AddComponent<TagComponent>(handle).Deserialize(entityJson["Tag"]);
    if (entityJson.contains("Transform"))
        scene.GetComponent<TransformComponent>(handle).Deserialize(entityJson["Transform"]);

    if (entityJson.contains("ParentUUID"))
        scene.GetComponent<SceneTreeComponent>(handle).parentUUID = entityJson["ParentUUID"];
    if (entityJson.contains("IsActive"))
        scene.GetComponent<SceneTreeComponent>(handle).isSelfActive = entityJson["IsActive"].get<bool>();
    else if (entityJson.contains("Tag") && entityJson["Tag"].is_object() && entityJson["Tag"].contains("isActive"))
        scene.GetComponent<SceneTreeComponent>(handle).isSelfActive = entityJson["Tag"]["isActive"].get<bool>();

    if (entityJson.contains("Material"))
        scene.AddComponent<MaterialComponent>(handle).Deserialize(entityJson["Material"]);

    if (entityJson.contains("Mesh"))
    {
        auto& comp = scene.AddComponent<MeshComponent>(handle);
        comp.Deserialize(entityJson["Mesh"]);
        if (!scene.HasComponent<MeshRendererComponent>(handle))
            scene.AddComponent<MeshRendererComponent>(handle, comp.GetMesh());
        else
            scene.GetComponent<MeshRendererComponent>(handle).RecreateFromMesh(comp.GetMesh());
    }

    const char* meshRendererKey = entityJson.contains("MeshRendererComponent") ? "MeshRendererComponent"
        : (entityJson.contains("MeshRenderer") ? "MeshRenderer" : nullptr);
    if (meshRendererKey)
    {
        if (!scene.HasComponent<MeshRendererComponent>(handle))
        {
            if (scene.HasComponent<MeshComponent>(handle))
                scene.AddComponent<MeshRendererComponent>(handle, scene.GetComponent<MeshComponent>(handle).GetMesh());
            else
                scene.AddComponent<MeshRendererComponent>(handle);
        }
        scene.GetComponent<MeshRendererComponent>(handle).Deserialize(entityJson[meshRendererKey]);
    }

    if (entityJson.contains("VisibilityRangeComponent"))
    {
        if (!scene.HasComponent<VisibilityRangeComponent>(handle))
            scene.AddComponent<VisibilityRangeComponent>(handle);
        scene.GetComponent<VisibilityRangeComponent>(handle).Deserialize(entityJson["VisibilityRangeComponent"]);
    }

    if (entityJson.contains("PointLight"))
        scene.AddComponent<PointLightComponent>(handle).Deserialize(entityJson["PointLight"]);
    if (entityJson.contains("DirectionalLight"))
        scene.AddComponent<DirectionalLightComponent>(handle).Deserialize(entityJson["DirectionalLight"]);
    if (entityJson.contains("SpotLight"))
        scene.AddComponent<SpotLightComponent>(handle).Deserialize(entityJson["SpotLight"]);
    if (entityJson.contains("CameraComponent"))
        scene.AddComponent<CameraComponent>(handle).Deserialize(entityJson["CameraComponent"]);
    if (entityJson.contains("ScriptComponent"))
        scene.AddComponent<ScriptComponent>(handle).Deserialize(entityJson["ScriptComponent"]);

    if (entityJson.contains("RigidbodyComponent"))
    {
        auto& rb = scene.AddComponent<RigidbodyComponent>(handle);
        rb.Deserialize(entityJson["RigidbodyComponent"]);
        rb.RuntimeBodyID = JPH::BodyID();
        rb.SetShapeDirty();
    }
    if (entityJson.contains("CharacterBodyComponent"))
    {
        auto& cb = scene.AddComponent<CharacterBodyComponent>(handle);
        cb.Deserialize(entityJson["CharacterBodyComponent"]);
        cb.character = nullptr;
        cb.SetShapeDirty();
    }
    if (entityJson.contains("PhysicsConstraintComponent"))
    {
        auto& constraint = scene.AddComponent<PhysicsConstraintComponent>(handle);
        constraint.Deserialize(entityJson["PhysicsConstraintComponent"]);
        constraint.runtimeConstraint = nullptr;
        constraint.SetDirty();
    }
    if (entityJson.contains("BoxColliderComponent"))
        scene.AddComponent<BoxColliderComponent>(handle).Deserialize(entityJson["BoxColliderComponent"]);
    if (entityJson.contains("SphereColliderComponent"))
        scene.AddComponent<SphereColliderComponent>(handle).Deserialize(entityJson["SphereColliderComponent"]);
    if (entityJson.contains("CapsuleColliderComponent"))
        scene.AddComponent<CapsuleColliderComponent>(handle).Deserialize(entityJson["CapsuleColliderComponent"]);
    if (entityJson.contains("CylinderColliderComponent"))
        scene.AddComponent<CylinderColliderComponent>(handle).Deserialize(entityJson["CylinderColliderComponent"]);
    if (entityJson.contains("MeshColliderComponent"))
        scene.AddComponent<MeshColliderComponent>(handle).Deserialize(entityJson["MeshColliderComponent"]);
    if (entityJson.contains("ConvexHullColliderComponent"))
        scene.AddComponent<ConvexHullColliderComponent>(handle).Deserialize(entityJson["ConvexHullColliderComponent"]);

    if (entityJson.contains("NavMeshSurfaceComponent"))
        scene.AddComponent<NavMeshSurfaceComponent>(handle).Deserialize(entityJson["NavMeshSurfaceComponent"]);
    if (entityJson.contains("NavMeshAgentComponent"))
        scene.AddComponent<NavMeshAgentComponent>(handle).Deserialize(entityJson["NavMeshAgentComponent"]);
    if (entityJson.contains("NavMeshObstacleComponent"))
        scene.AddComponent<NavMeshObstacleComponent>(handle).Deserialize(entityJson["NavMeshObstacleComponent"]);

    if (entityJson.contains("AudioEmitterComponent"))
    {
        auto& audio = scene.AddComponent<AudioEmitterComponent>(handle);
        audio.Deserialize(entityJson["AudioEmitterComponent"]);
        audio.instanceID = UINT32_MAX;
        audio.prevPosValid = false;
    }

    if (entityJson.contains("ParticleEmitterComponent"))
        scene.AddComponent<ParticleEmitterComponent>(handle).Deserialize(entityJson["ParticleEmitterComponent"]);
    if (entityJson.contains("DecalComponent"))
        scene.AddComponent<DecalComponent>(handle).Deserialize(entityJson["DecalComponent"]);
    if (entityJson.contains("ReflectionProbeComponent"))
        scene.AddComponent<ReflectionProbeComponent>(handle).Deserialize(entityJson["ReflectionProbeComponent"]);
    if (entityJson.contains("TerrainComponent"))
        scene.AddComponent<TerrainComponent>(handle).Deserialize(entityJson["TerrainComponent"]);
    if (entityJson.contains("TerrainColliderComponent"))
        scene.AddComponent<TerrainColliderComponent>(handle).Deserialize(entityJson["TerrainColliderComponent"]);

    if (entityJson.contains("AnimatorComponent"))
        scene.AddComponent<AnimatorComponent>(handle).Deserialize(entityJson["AnimatorComponent"]);

    if (entityJson.contains("SkeletalMeshComponent"))
    {
        auto& comp = scene.AddComponent<SkeletalMeshComponent>(handle);
        comp.Deserialize(entityJson["SkeletalMeshComponent"]);
        if (!scene.HasComponent<SkeletalMeshRendererComponent>(handle))
            scene.AddComponent<SkeletalMeshRendererComponent>(handle, comp.GetMesh());
        else
            scene.GetComponent<SkeletalMeshRendererComponent>(handle).RecreateFromMesh(comp.GetMesh());
    }

    const char* skelRendererKey = entityJson.contains("SkeletalMeshRendererComponent") ? "SkeletalMeshRendererComponent"
        : (entityJson.contains("SkeletalMeshRenderer") ? "SkeletalMeshRenderer" : nullptr);
    if (skelRendererKey)
    {
        if (!scene.HasComponent<SkeletalMeshRendererComponent>(handle))
        {
            if (scene.HasComponent<SkeletalMeshComponent>(handle))
                scene.AddComponent<SkeletalMeshRendererComponent>(handle, scene.GetComponent<SkeletalMeshComponent>(handle).GetMesh());
            else
                scene.AddComponent<SkeletalMeshRendererComponent>(handle);
        }
        scene.GetComponent<SkeletalMeshRendererComponent>(handle).Deserialize(entityJson[skelRendererKey]);
    }

    if (entityJson.contains("SkeletonComponent"))
        scene.AddComponent<SkeletonComponent>(handle).Deserialize(entityJson["SkeletonComponent"]);
    if (entityJson.contains("BlendShapeComponent"))
        scene.AddComponent<BlendShapeComponent>(handle).Deserialize(entityJson["BlendShapeComponent"]);
    if (entityJson.contains("SpringBoneComponent"))
        scene.AddComponent<SpringBoneComponent>(handle).Deserialize(entityJson["SpringBoneComponent"]);
    if (entityJson.contains("IKComponent"))
        scene.AddComponent<IKComponent>(handle).Deserialize(entityJson["IKComponent"]);
    if (entityJson.contains("BoneAttachmentComponent"))
        scene.AddComponent<BoneAttachmentComponent>(handle).Deserialize(entityJson["BoneAttachmentComponent"]);

    if (entityJson.contains("UICanvasComponent"))
        scene.AddComponent<UICanvasComponent>(handle).Deserialize(entityJson["UICanvasComponent"]);
    if (entityJson.contains("RectTransformComponent"))
        scene.AddComponent<RectTransformComponent>(handle).Deserialize(entityJson["RectTransformComponent"]);
    if (entityJson.contains("UIImageComponent"))
        scene.AddComponent<UIImageComponent>(handle).Deserialize(entityJson["UIImageComponent"]);
    if (entityJson.contains("UITextComponent"))
        scene.AddComponent<UITextComponent>(handle).Deserialize(entityJson["UITextComponent"]);
    if (entityJson.contains("UIButtonComponent"))
        scene.AddComponent<UIButtonComponent>(handle).Deserialize(entityJson["UIButtonComponent"]);
    if (entityJson.contains("UISliderComponent"))
        scene.AddComponent<UISliderComponent>(handle).Deserialize(entityJson["UISliderComponent"]);
    if (entityJson.contains("UIProgressBarComponent"))
        scene.AddComponent<UIProgressBarComponent>(handle).Deserialize(entityJson["UIProgressBarComponent"]);
    if (entityJson.contains("UICheckboxComponent"))
        scene.AddComponent<UICheckboxComponent>(handle).Deserialize(entityJson["UICheckboxComponent"]);
    if (entityJson.contains("UIPanelComponent"))
        scene.AddComponent<UIPanelComponent>(handle).Deserialize(entityJson["UIPanelComponent"]);
    if (entityJson.contains("UILayoutGroupComponent"))
        scene.AddComponent<UILayoutGroupComponent>(handle).Deserialize(entityJson["UILayoutGroupComponent"]);
    if (entityJson.contains("UITextInputComponent"))
        scene.AddComponent<UITextInputComponent>(handle).Deserialize(entityJson["UITextInputComponent"]);
    if (entityJson.contains("UIScrollRectComponent"))
        scene.AddComponent<UIScrollRectComponent>(handle).Deserialize(entityJson["UIScrollRectComponent"]);
    if (entityJson.contains("UITabContainerComponent"))
        scene.AddComponent<UITabContainerComponent>(handle).Deserialize(entityJson["UITabContainerComponent"]);

    if (entityJson.contains("Prefab"))
    {
        AssetUUID pUUID = ParsePrefabUUID(entityJson);
        if (pUUID.IsValid())
            scene.AddComponent<PrefabComponent>(handle, pUUID, ParsePrefabOverrides(entityJson));
    }
}

}
