#include "editorpch.h"
#include "Asset/AssetRegistry.h"
#include "Scene/SceneManager.h"
#include "EditorActions.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "Scene/Scene.h"
#include "Scene/Entity.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/ParticleEmitterComponent.h"
#include "Scene/Components/AudioEmitterComponent.h"
#include "Scene/Components/DecalComponent.h"
#include "Scene/Components/DirectionalLightComponent.h"
#include "Scene/Components/PointLightComponent.h"
#include "Scene/Components/SpotLightComponent.h"
#include "Scene/Components/ReflectionProbeComponent.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/MaterialComponent.h"
#include "Scene/Components/ScriptComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Scene/Components/UIComponents.h"
#include "Script/ScriptPropertyRegistry.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetMeta.h"
#include "Commands/CommandHistory.h"
#include "Commands/EntityLifecycleCommands.h"
#include "Commands/ComponentCommands.h"
#include "EditorSelection.h"
#include "EditorUtils.h"
#include "GUI/EditorModal.h"
#include "GUI/EditorToast.h"
#include "GUI/Panels/Inspector/TerrainInspectors.h"
#include <imgui.h>
#include <algorithm>
#include <filesystem>

namespace rv {

namespace {

void FinalizeCreatedEntity(Scene& scene, entt::entity handle, const EntityCreationOptions& options, bool applyPosition)
{
    if (handle == entt::null || !scene.GetRegistry().valid(handle))
        return;

    if (options.parent != entt::null && scene.GetRegistry().valid(options.parent))
    {
        scene.SetParentKeepLocal(handle, options.parent);
    }

    if (applyPosition && options.useSpawnPosition && scene.HasComponent<TransformComponent>(handle))
    {
        scene.GetComponent<TransformComponent>(handle).SetPosition(options.spawnPosition);
    }

    CommandHistory::Get().Execute(std::make_unique<CreateEntityCommand>(&scene, handle));
    EditorSelection::Get().Select(handle);
    scene.SetDirty(true);
}

} // namespace

entt::entity EditorActions::DrawCreateEntityMenu(Scene& scene, const EntityCreationOptions& options)
{
    entt::entity created = entt::null;

    if (ImGui::MenuItem("Create Empty Entity"))
    {
        created = scene.CreateEntity("New Entity");
        FinalizeCreatedEntity(scene, created, options, true);
    }

    if (ImGui::MenuItem("Camera"))
    {
        created = scene.CreateEntity("Camera");
        scene.AddComponent<CameraComponent>(created);
        FinalizeCreatedEntity(scene, created, options, true);
    }

    if (ImGui::MenuItem("Particle Emitter"))
    {
        Entity emitterEntity = EditorUtils::LoadPrimitive(scene, "Quad");
        if (emitterEntity)
        {
            if (emitterEntity.HasComponent<RigidbodyComponent>())
                emitterEntity.RemoveComponent<RigidbodyComponent>();
            if (emitterEntity.HasComponent<ConvexHullColliderComponent>())
                emitterEntity.RemoveComponent<ConvexHullColliderComponent>();

            emitterEntity.GetComponent<TagComponent>().tag = "Particle Emitter";
            emitterEntity.AddComponent<ParticleEmitterComponent>();
            created = emitterEntity.GetHandle();
            FinalizeCreatedEntity(scene, created, options, true);
        }
    }

    if (ImGui::MenuItem("Audio Emitter"))
    {
        created = scene.CreateEntity("AudioEmitter");
        scene.AddComponent<AudioEmitterComponent>(created);
        FinalizeCreatedEntity(scene, created, options, true);
    }

    if (ImGui::MenuItem("Decal"))
    {
        created = scene.CreateEntity("Decal");
        if (scene.HasComponent<TransformComponent>(created))
            scene.GetComponent<TransformComponent>(created).SetEulerRotation(glm::vec3(-90.0f, 0.0f, 0.0f));
        scene.AddComponent<DecalComponent>(created);
        FinalizeCreatedEntity(scene, created, options, true);
    }

    if (ImGui::BeginMenu("3D Objects"))
    {
        auto createPrimitive = [&](const std::string& name) {
            Entity prim = EditorUtils::LoadPrimitive(scene, name);
            if (prim.GetHandle() != entt::null)
            {
                created = prim.GetHandle();
                FinalizeCreatedEntity(scene, created, options, false);
                if (options.useSpawnPosition && scene.HasComponent<TransformComponent>(created))
                {
                    glm::vec3 pos = options.spawnPosition;
                    if (options.surfaceNormal.has_value())
                        pos += options.surfaceNormal.value() * 0.5f;
                    scene.GetComponent<TransformComponent>(created).SetPosition(pos);
                }
            }
        };

        const char* primitives[] = { "Cube", "Sphere", "Cylinder", "Quad", "Cone", "Capsule", "Torus", "Plane", "Monkey" };
        for (const char* primName : primitives)
        {
            if (ImGui::MenuItem(primName))
                createPrimitive(primName);
        }

        ImGui::Separator();
        if (ImGui::MenuItem("Terrain"))
        {
            glm::vec3 pos = options.useSpawnPosition ? options.spawnPosition : glm::vec3(0.0f);
            Entity terrainEnt = TerrainInspectors::CreateTerrainEntityWithNewAsset(scene, pos);
            created = terrainEnt.GetHandle();
            FinalizeCreatedEntity(scene, created, options, false);
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Lights"))
    {
        if (ImGui::MenuItem("Directional Light"))
        {
            created = scene.CreateEntity("DirectionalLight");
            if (scene.HasComponent<TransformComponent>(created))
                scene.GetComponent<TransformComponent>(created).SetEulerRotation(glm::vec3(-60.0f, -90.0f, 0.0f));
            scene.AddComponent<DirectionalLightComponent>(created);
            FinalizeCreatedEntity(scene, created, options, true);
        }
        if (ImGui::MenuItem("Point Light"))
        {
            created = scene.CreateEntity("PointLight");
            scene.AddComponent<PointLightComponent>(created);
            FinalizeCreatedEntity(scene, created, options, true);
        }
        if (ImGui::MenuItem("Spot Light"))
        {
            created = scene.CreateEntity("SpotLight");
            if (scene.HasComponent<TransformComponent>(created))
                scene.GetComponent<TransformComponent>(created).SetEulerRotation(glm::vec3(-90.0f, 0.0f, 0.0f));
            scene.AddComponent<SpotLightComponent>(created);
            FinalizeCreatedEntity(scene, created, options, true);
        }
        if (ImGui::MenuItem("Reflection Probe"))
        {
            created = scene.CreateEntity("Reflection Probe");
            scene.AddComponent<ReflectionProbeComponent>(created);
            FinalizeCreatedEntity(scene, created, options, true);
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("UI"))
    {
        if (ImGui::MenuItem("UI Canvas"))
        {
            created = scene.CreateEntity("Canvas");
            scene.AddComponent<UICanvasComponent>(created);
            scene.AddComponent<RectTransformComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Text"))
        {
            created = scene.CreateEntity("UI Text");
            scene.AddComponent<RectTransformComponent>(created);
            scene.AddComponent<UITextComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Button"))
        {
            created = scene.CreateEntity("UI Button");
            scene.AddComponent<RectTransformComponent>(created);
            scene.AddComponent<UIButtonComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Image"))
        {
            created = scene.CreateEntity("UI Image");
            scene.AddComponent<RectTransformComponent>(created);
            scene.AddComponent<UIImageComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Slider"))
        {
            created = scene.CreateEntity("UI Slider");
            scene.AddComponent<RectTransformComponent>(created);
            scene.AddComponent<UISliderComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Progress Bar"))
        {
            created = scene.CreateEntity("UI Progress Bar");
            scene.AddComponent<RectTransformComponent>(created);
            scene.AddComponent<UIProgressBarComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Checkbox"))
        {
            created = scene.CreateEntity("UI Checkbox");
            scene.AddComponent<RectTransformComponent>(created);
            scene.AddComponent<UICheckboxComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Panel"))
        {
            created = scene.CreateEntity("UI Panel");
            auto& rect = scene.AddComponent<RectTransformComponent>(created);
            rect.size = { 300.0f, 200.0f };
            scene.AddComponent<UIPanelComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Vertical Container"))
        {
            created = scene.CreateEntity("UI Vertical Container");
            auto& rect = scene.AddComponent<RectTransformComponent>(created);
            rect.size = { 200.0f, 300.0f };
            auto& lg = scene.AddComponent<UILayoutGroupComponent>(created);
            lg.type = UILayoutType::Vertical;
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Horizontal Container"))
        {
            created = scene.CreateEntity("UI Horizontal Container");
            auto& rect = scene.AddComponent<RectTransformComponent>(created);
            rect.size = { 400.0f, 60.0f };
            auto& lg = scene.AddComponent<UILayoutGroupComponent>(created);
            lg.type = UILayoutType::Horizontal;
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Text Input"))
        {
            created = scene.CreateEntity("UI Text Input");
            auto& rect = scene.AddComponent<RectTransformComponent>(created);
            rect.size = { 200.0f, 36.0f };
            scene.AddComponent<UITextInputComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Scroll View"))
        {
            created = scene.CreateEntity("UI Scroll View");
            auto& rect = scene.AddComponent<RectTransformComponent>(created);
            rect.size = { 250.0f, 200.0f };
            scene.AddComponent<UIScrollRectComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        if (ImGui::MenuItem("UI Tab Container"))
        {
            created = scene.CreateEntity("UI Tab Container");
            auto& rect = scene.AddComponent<RectTransformComponent>(created);
            rect.size = { 350.0f, 250.0f };
            scene.AddComponent<UITabContainerComponent>(created);
            FinalizeCreatedEntity(scene, created, options, false);
        }
        ImGui::EndMenu();
    }

    return created;
}

AssetDropKind EditorActions::ClassifyAssetPath(const std::string& pathStr, std::string* outResolvedPrefabPath)
{
    if (pathStr.ends_with(".lua"))
        return AssetDropKind::Script;

    if (pathStr.ends_with(".rterrain"))
        return AssetDropKind::Terrain;

    bool isMaterial = pathStr.ends_with(".rmat") || pathStr.ends_with(".Material");
    if (!isMaterial && pathStr.find('#') != std::string::npos)
    {
        AssetUUID subUUID = EditorUtils::ReadUUIDFromMeta(pathStr);
        if (subUUID.IsValid())
        {
            auto hashPos = pathStr.find('#');
            auto basePath = pathStr.substr(0, hashPos);
            auto metaPath = AssetMeta::GetMetaPath(basePath);
            AssetMeta meta;
            if (meta.LoadFromFile(metaPath))
            {
                for (const auto& sub : meta.subAssets)
                {
                    if (sub.uuid == subUUID && sub.type == "Material")
                    {
                        isMaterial = true;
                        break;
                    }
                }
            }
        }
    }
    if (isMaterial)
        return AssetDropKind::Material;

    std::string prefabPath = pathStr;
    if (!prefabPath.ends_with(".rprefab"))
    {
        std::filesystem::path candidate(prefabPath);
        candidate.replace_extension(".rprefab");
        if (std::filesystem::exists(candidate))
            prefabPath = candidate.string();
    }
    if (prefabPath.ends_with(".rprefab"))
    {
        if (outResolvedPrefabPath)
            *outResolvedPrefabPath = prefabPath;
        return AssetDropKind::Prefab;
    }

    return AssetDropKind::Unknown;
}

bool EditorActions::AssignMaterialToEntity(Scene& scene, entt::entity targetEntity, const std::string& assetPath)
{
    if (targetEntity == entt::null || !scene.GetRegistry().valid(targetEntity))
        return false;

    auto& assetRegistry = AssetManager::Get().GetRegistry();
    AssetUUID matUUID = EditorUtils::ReadUUIDFromMeta(assetPath);
    if (!matUUID.IsValid())
        matUUID = assetRegistry.GetUUID(assetPath);
    if (!matUUID.IsValid())
        matUUID = assetRegistry.GetOrCreateMeta(assetPath).uuid;

    if (!matUUID.IsValid())
    {
        LOG_WARN("[EditorActions] Failed to resolve UUID for material: {}", assetPath);
        return false;
    }

    json before = SceneSerializer::SerializeEntity(scene, targetEntity, false);
    if (scene.HasComponent<MaterialComponent>(targetEntity))
    {
        scene.GetComponent<MaterialComponent>(targetEntity).SetMaterial(matUUID);
    }
    else
    {
        auto& matComp = scene.AddComponent<MaterialComponent>(targetEntity);
        matComp.SetMaterial(matUUID);
    }
    json after = SceneSerializer::SerializeEntity(scene, targetEntity, false);

    if (before != after)
    {
        CommandHistory::Get().Execute(std::make_unique<EntitySnapshotCommand>(
            &scene, targetEntity, before, after, "Assign Material"));
        scene.SetDirty(true);
    }
    EditorSelection::Get().Select(targetEntity);
    return true;
}

bool EditorActions::AttachScriptToEntity(Scene& scene, entt::entity targetEntity, const std::string& assetPath)
{
    if (targetEntity == entt::null || !scene.GetRegistry().valid(targetEntity))
        return false;

    auto& assetRegistry = AssetManager::Get().GetRegistry();
    AssetMeta scriptMeta = assetRegistry.GetOrCreateMeta(assetPath);
    AssetUUID scriptUUID = scriptMeta.uuid;
    if (!scriptUUID.IsValid())
        scriptUUID = EditorUtils::ReadUUIDFromMeta(assetPath);
    if (!scriptUUID.IsValid())
        scriptUUID = assetRegistry.GetUUID(assetPath);

    if (!scriptUUID.IsValid())
    {
        LOG_WARN("[EditorActions] Failed to resolve UUID for script: {}", assetPath);
        return false;
    }

    json before = SceneSerializer::SerializeEntity(scene, targetEntity, false);
    if (scene.HasComponent<ScriptComponent>(targetEntity))
    {
        auto& scriptComp = scene.GetComponent<ScriptComponent>(targetEntity);
        if (scriptComp.scriptAssetUUID != scriptUUID)
        {
            scriptComp.scriptAssetUUID = scriptUUID;
            scriptComp.propertyValues = json::object();
            ScriptPropertyRegistry::InvalidateScriptPropertyDefs(scriptUUID);
        }
    }
    else
    {
        auto& scriptComp = scene.AddComponent<ScriptComponent>(targetEntity);
        scriptComp.scriptAssetUUID = scriptUUID;
        scriptComp.propertyValues = json::object();
        ScriptPropertyRegistry::InvalidateScriptPropertyDefs(scriptUUID);
    }
    json after = SceneSerializer::SerializeEntity(scene, targetEntity, false);

    if (before != after)
    {
        CommandHistory::Get().Execute(std::make_unique<EntitySnapshotCommand>(
            &scene, targetEntity, before, after, "Attach Script"));
        scene.SetDirty(true);
    }
    EditorSelection::Get().Select(targetEntity);
    return true;
}

entt::entity EditorActions::InstantiateAssetInScene(Scene& scene, const std::string& assetPath, const glm::vec3& position, entt::entity parent)
{
    std::string resolvedPrefabPath;
    AssetDropKind kind = ClassifyAssetPath(assetPath, &resolvedPrefabPath);

    if (kind == AssetDropKind::Terrain)
    {
        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(assetPath);
        if (!uuid.IsValid())
            return entt::null;

        std::string stem = std::filesystem::path(assetPath).stem().string();
        Entity ent = scene.CreateEntity(stem.empty() ? "Terrain" : stem);
        ent.GetComponent<TransformComponent>().SetPosition(position);
        ent.AddComponent<TerrainComponent>().SetTerrainAsset(uuid);
        ent.AddComponent<TerrainColliderComponent>();
        if (parent != entt::null && scene.GetRegistry().valid(parent))
            scene.SetParent(ent.GetHandle(), parent);

        CommandHistory::Get().Execute(std::make_unique<CreateEntityCommand>(&scene, ent.GetHandle()));
        EditorSelection::Get().Select(ent.GetHandle());
        scene.SetDirty(true);
        return ent.GetHandle();
    }

    if (kind == AssetDropKind::Prefab)
    {
        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(resolvedPrefabPath);
        if (!uuid.IsValid())
        {
            LOG_WARN("[EditorActions] Failed to read UUID from meta for: {}", resolvedPrefabPath);
            return entt::null;
        }

        entt::entity targetParent = (parent != entt::null && scene.GetRegistry().valid(parent)) ? parent : scene.GetRootEntity();
        Entity inst = scene.Instantiate(uuid, position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), targetParent);
        if (inst.GetHandle() != entt::null)
        {
            CommandHistory::Get().Execute(std::make_unique<CreateEntityCommand>(&scene, inst.GetHandle()));
            EditorSelection::Get().Select(inst.GetHandle());
            scene.SetDirty(true);
            return inst.GetHandle();
        }
    }

    return entt::null;
}

void EditorActions::PlayScene(Engine& engine)
{
    engine.GetSceneManager().PlayScene();
}

void EditorActions::PauseScene(Engine& engine)
{
    engine.GetSceneManager().PauseScene();
}

void EditorActions::StepScene(Engine& engine)
{
    engine.GetSceneManager().StepScene();
}

void EditorActions::StopScene(Engine& engine)
{
    engine.GetSceneManager().StopScene();
    EditorSelection::Get().Clear();
    CommandHistory::Get().SetCurrentScene(&engine.GetActiveScene());
}

void EditorActions::TogglePlayScene(Engine& engine)
{
    if (engine.GetActiveScene().GetState() == SceneState::PLAY)
        StopScene(engine);
    else
        PlayScene(engine);
}

void EditorActions::DuplicateSelectedEntities(Scene& scene)
{
    if (EditorSelection::Get().IsEmpty())
        return;

    auto& reg = scene.GetRegistry();
    auto rootEntity = scene.GetRootEntity();
    const auto& selected = EditorSelection::Get().GetSelectedEntities();
    entt::entity primary = EditorSelection::Get().GetPrimary();

    auto isDescendantOfAny = [&](entt::entity e, const std::vector<entt::entity>& entityList) -> bool {
        entt::entity cur = e;
        while (cur != entt::null && reg.valid(cur) && scene.HasComponent<SceneTreeComponent>(cur))
        {
            entt::entity parent = scene.GetComponent<SceneTreeComponent>(cur).parent;
            if (parent == entt::null || parent == rootEntity)
                break;
            if (std::find(entityList.begin(), entityList.end(), parent) != entityList.end())
                return true;
            cur = parent;
        }
        return false;
    };

    std::vector<entt::entity> newSelection;
    entt::entity newPrimary = entt::null;
    for (auto e : selected)
    {
        if (e != entt::null && reg.valid(e) && !isDescendantOfAny(e, selected))
        {
            Entity duplicated = scene.DuplicateEntity(e);
            if (duplicated.GetHandle() != entt::null)
            {
                newSelection.push_back(duplicated.GetHandle());
                if (e == primary)
                    newPrimary = duplicated.GetHandle();
            }
        }
    }

    if (!newSelection.empty())
    {
        CommandHistory::Get().Execute(std::make_unique<DuplicateEntityCommand>(&scene, newSelection));
        EditorSelection::Get().SetSelection(newSelection, newPrimary);
        scene.SetDirty(true);
    }
}

void EditorActions::DeleteSelectedEntities(Scene& scene)
{
    const auto& selected = EditorSelection::Get().GetSelectedEntities();
    if (selected.empty())
        return;

    auto cmd = std::make_unique<DeleteEntityCommand>(&scene, selected);
    CommandHistory::Get().Execute(std::move(cmd));
    EditorSelection::Get().Clear();
    scene.SetDirty(true);
}

void EditorActions::NewScene(Engine& engine)
{
    EditorModal::ConfirmUnsavedScene(engine, [&engine]() {
        EditorUtils::CreateScene(engine);
        CommandHistory::Get().Clear();
        EditorToast::Info("Created new scene");
    }, "creating a new scene");
}

void EditorActions::OpenScene(Engine& engine)
{
    EditorModal::ConfirmUnsavedScene(engine, [&engine]() {
        EditorUtils::OpenScene(engine);
    }, "opening another scene");
}

bool EditorActions::SaveScene(Engine& engine)
{
    if (EditorUtils::SaveScene(engine))
    {
        engine.GetProjectManager().SaveActiveProject();
        EditorToast::Success("Scene saved");
        return true;
    }
    return false;
}

bool EditorActions::SaveSceneAs(Engine& engine)
{
    if (EditorUtils::SaveSceneAs(engine))
    {
        EditorToast::Success("Scene saved");
        return true;
    }
    return false;
}

bool EditorActions::SavePlayModeChanges(Engine& engine)
{
    Scene& activeScene = engine.GetActiveScene();
    const SceneState state = activeScene.GetState();
    if (state != SceneState::PLAY && state != SceneState::PAUSE)
    {
        LOG_WARN("Play mode save can only be used in PLAY or PAUSE mode.");
        return false;
    }

    if (activeScene.GetPath().empty())
    {
        LOG_WARN("Cannot save play mode changes: scene has no file path.");
        EditorToast::Warning("Cannot save play mode changes: scene has no file path");
        return false;
    }

    if (EditorUtils::SavePlayModeChanges(engine))
    {
        engine.GetProjectManager().SaveActiveProject();
        EditorToast::Success("Play mode changes saved (excluding Transform)");
        return true;
    }
    return false;
}

}
