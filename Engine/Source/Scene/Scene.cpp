#include "rvelapch.h"
#include "Scene.h"
#include "Animation/PropertyBindingRegistry.h"
#include "SceneManager.h"
#include "SceneSerializer.h"
#include "Entity.h"
#include "Core/Time.h"
#include "Core/Log.h"
#include "Core/Engine.h"
#include "Utils/Serializer.h"
#include "Utils/ProjectManager.h"
#include "EntityUUID.h"
#include "Asset/Types/PrefabAsset.h"
#include "Asset/AssetManager.h"
#include <glm/gtx/matrix_decompose.hpp>
#include "Renderer/RenderLayer.h"
#include "Renderer/ReflectionProbeManager.h"
#include "Components.h"
#include "Components/AutoloadComponent.h"
#include "Components/ScriptComponent.h"
#include "Input/Input.h"

using namespace rv;

static void RegisterSceneAnimationBindings()
{
    static bool s_Registered = false;
    if (s_Registered)
        return;
    s_Registered = true;

    auto& registry = Animation::PropertyBindingRegistry::Get();

    registry.Register<glm::vec3>("TransformComponent.position",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<TransformComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<TransformComponent>(e).SetPosition(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<TransformComponent>(e).GetPosition(); }
    );

    registry.Register<glm::quat>("TransformComponent.rotation",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<TransformComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::quat& val) { reg.get<TransformComponent>(e).SetRotation(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<TransformComponent>(e).GetRotation(); }
    );

    registry.Register<glm::vec3>("TransformComponent.scale",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<TransformComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<TransformComponent>(e).SetScale(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<TransformComponent>(e).GetScale(); }
    );

    registry.Register<glm::vec3>("PointLightComponent.color",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<PointLightComponent>(e).color = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).color; }
    );

    registry.Register<float>("PointLightComponent.intensity",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<PointLightComponent>(e).intensity = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).intensity; }
    );

    registry.Register<float>("PointLightComponent.radius",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<PointLightComponent>(e).radius = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).radius; }
    );

    registry.Register<bool>("PointLightComponent.castShadows",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<PointLightComponent>(e).castShadows = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).castShadows; }
    );

    registry.Register<bool>("MeshRendererComponent.castShadows",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MeshRendererComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<MeshRendererComponent>(e).SetCastShadow(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MeshRendererComponent>(e).IsCastShadow(); }
    );

    registry.Register<bool>("SkeletalMeshRendererComponent.castShadows",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<SkeletalMeshRendererComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<SkeletalMeshRendererComponent>(e).SetCastShadow(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<SkeletalMeshRendererComponent>(e).IsCastShadow(); }
    );

    registry.Register<float>("CameraComponent.FOV",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<CameraComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<CameraComponent>(e).SetFOV(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<CameraComponent>(e).GetFOV(); }
    );

    registry.Register<bool>("CameraComponent.isActive",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<CameraComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<CameraComponent>(e).isActive = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<CameraComponent>(e).isActive; }
    );

    registry.Register<glm::vec4>("MaterialComponent.albedoColor",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec4& val) { reg.get<MaterialComponent>(e).SetAlbedoColor(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetAlbedoColor(); }
    );

    registry.Register<glm::vec3>("MaterialComponent.emissiveColor",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<MaterialComponent>(e).SetEmissiveColor(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetEmissiveColor(); }
    );

    registry.Register<float>("MaterialComponent.metallic",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<MaterialComponent>(e).SetMetallic(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetMetallic(); }
    );

    registry.Register<float>("MaterialComponent.roughness",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<MaterialComponent>(e).SetRoughness(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetRoughness(); }
    );
}

Scene::Scene(const std::string& sceneName) : m_Registry() , 
m_ScriptSystem(*this), 
m_CameraSystem(*this), 
m_LightSystem(*this),
m_TransformSystem(*this),
m_PhysicsSystem(*this),
m_AudioSystem(*this),
m_ParticleSystem(*this),
m_AnimationSystem(*this),
m_NavigationSystem(*this)
{
    m_ScenePath = "";
    m_SceneName = sceneName;
    m_RootEntity = m_Registry.create();
    Entity entity(m_RootEntity, this);
    entity.AddComponent<TransformComponent>(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(1.0f));
    entity.AddComponent<SceneTreeComponent>();
    entity.AddComponent<TagComponent>(sceneName);
    entity.AddComponent<UUIDComponent>(EntityUUIDGenerator::Generate());
    m_EntityMap[entity.GetUUID()] = (entt::entity)m_RootEntity;
    m_IsDirty = false;
    RegisterSceneAnimationBindings();
}

Scene::~Scene()
{
    m_Registry.clear();
}

void Scene::SetState(SceneState newState)
{
    if (newState == m_State) return;

    if (m_State == SceneState::PLAY && newState == SceneState::PAUSE)
    {
        m_State = newState;
        m_ScriptSystem.OnScenePaused();
        return;
    }

    if (m_State == SceneState::PAUSE && newState == SceneState::PLAY)
    {
        m_State = newState;
        m_ScriptSystem.OnSceneResumed();
        return;
    }

    if (m_State == SceneState::EDIT && newState == SceneState::PLAY)
        OnStart();
    if ((m_State == SceneState::PLAY || m_State == SceneState::PAUSE) && newState == SceneState::EDIT)
        OnStop();
    m_State = newState;
}


void Scene::InstantiateAutoloads()
{
    if (!ProjectManager::IsProjectLoaded()) return;
    auto activeProj = ProjectManager::GetActiveProject();
    if (!activeProj) return;

    const auto& autoloads = activeProj->GetSettings().autoloads;
    if (autoloads.empty()) return;

    for (const auto& entry : autoloads)
    {
        if (!entry.enabled || entry.name.empty() || entry.path.empty())
            continue;

        bool alreadyExists = false;
        auto view = m_Registry.view<AutoloadComponent>();
        for (auto existingHandle : view)
        {
            if (view.get<AutoloadComponent>(existingHandle).name == entry.name)
            {
                alreadyExists = true;
                break;
            }
        }
        if (alreadyExists) continue;

        std::filesystem::path p(entry.path);
        std::string ext = p.extension().string();
        bool isPrefab = (ext == ".rprefab" || ext == ".prefab");

        AssetUUID assetUUID = AssetManager::Get().GetRegistry().GetUUID(entry.path);
        if (!assetUUID.IsValid() && p.is_relative())
        {
            auto projPath = ProjectManager::GetProjectPath();
            if (!projPath.empty())
                assetUUID = AssetManager::Get().GetRegistry().GetUUID((projPath / p).lexically_normal());
        }
        if (!assetUUID.IsValid() && p.is_relative())
        {
            auto assetDir = ProjectManager::GetAssetDirectory();
            if (!assetDir.empty())
                assetUUID = AssetManager::Get().GetRegistry().GetUUID((assetDir / p).lexically_normal());
        }

        if (isPrefab)
        {
            if (!assetUUID.IsValid())
            {
                LOG_ERROR("[Autoload] Could not resolve prefab asset: {}", entry.path);
                continue;
            }

            Entity root = Instantiate(assetUUID);
            if (root.IsValid())
            {
                root.GetComponent<TagComponent>().tag = entry.name;
                root.AddComponent<AutoloadComponent>(entry.name, entry.path, true);
            }
        }
        else
        {
            if (!assetUUID.IsValid())
            {
                LOG_ERROR("[Autoload] Could not resolve script asset: {}", entry.path);
                continue;
            }

            Entity e = CreateEntity(entry.name);
            e.AddComponent<AutoloadComponent>(entry.name, entry.path, false);
            auto& sc = e.AddComponent<ScriptComponent>();
            sc.scriptAssetUUID = assetUUID;
        }
    }
}

bool Scene::IsAutoloadEntity(entt::entity entity)
{
    entt::entity cur = entity;
    while (cur != entt::null && m_Registry.valid(cur) && cur != m_RootEntity)
    {
        if (m_Registry.any_of<AutoloadComponent>(cur))
            return true;
        cur = GetParent(cur);
    }
    return false;
}

void Scene::OnStart()
{
    m_TransformSystem.Update();
    InstantiateAutoloads();
    if (Engine::Get())
    {
        Engine::Get()->GetSceneManager().RestoreAutoloadStates(*this);
    }
    m_TransformSystem.Update();
    BakeEnvironment();
    m_PhysicsSystem.OnStart();
    m_ScriptSystem.OnStart();
    m_AudioSystem.OnStart();
    m_AnimationSystem.OnStart();
    m_UISystem.Init();
    m_NavigationSystem.OnStart();
}

void Scene::OnUpdate(float dt)
{
    m_ScriptSystem.OnUpdate(dt);
    
    const bool inputEnabled = Input::IsGameplayInputEnabled() && !Input::IsMouseCaptured();
    float vpW = 1920.0f;
    float vpH = 1080.0f;
    if (Engine::Get())
    {
        const auto& rCtx = Engine::Get()->GetRenderLayer().GetRenderContext();
        if (rCtx.viewportWidth > 0 && rCtx.viewportHeight > 0)
        {
            vpW = static_cast<float>(rCtx.viewportWidth);
            vpH = static_cast<float>(rCtx.viewportHeight);
        }
    }

    // TODO: this is ... hmmmmmmmmmm
    glm::vec2 mousePos = inputEnabled ? Input::GetViewportMousePosition(vpW, vpH) : glm::vec2(-10000.0f);
    bool pressed = inputEnabled && Input::IsMouseButtonJustPressed(MouseCode::ButtonLeft);
    bool held = inputEnabled && Input::IsMouseButtonPressed(MouseCode::ButtonLeft);
    bool released = inputEnabled && Input::IsMouseButtonJustReleased(MouseCode::ButtonLeft);
    m_UISystem.Update(this, dt, glm::vec2(vpW, vpH), mousePos, pressed, held, released);




}

void rv::Scene::OnFixedUpdate(float dt)
{
    m_ScriptSystem.OnFixedUpdate(dt);
    m_PhysicsSystem.Step(dt);
}

void rv::Scene::OnLateUpdate(float dt)
{
    m_ScriptSystem.OnLateUpdate(dt);
}

void Scene::OnStop()
{
    m_UISystem.Shutdown();
    m_ScriptSystem.OnStop();
    m_AudioSystem.OnStop();
    m_NavigationSystem.OnStop();
    m_PhysicsSystem.OnStop();
    m_IsChangingScene = false;
}

Entity Scene::CreateEntityRaw()
{
    SetDirty(true);
    Entity e(m_Registry.create(), this);
    e.AddComponent<TransformComponent>();
    e.AddComponent<SceneTreeComponent>();
    e.AddComponent<UUIDComponent>();
    return e;
}

Entity Scene::CreateEntity(const std::string& name) {
    Entity entity = CreateEntityRaw();
    entity.GetComponent<UUIDComponent>().uuid = EntityUUIDGenerator::GeneratePersistent();
    entity.AddComponent<TagComponent>(name);
    SetParent(entity, m_RootEntity);
    m_EntityMap[entity.GetUUID()] = (entt::entity)entity;
    return entity;
}

Entity Scene::CreateEntityWithUUID(const std::string& name, EntityUUID uuid) {
    Entity entity = CreateEntityRaw();
    entity.GetComponent<UUIDComponent>().uuid = uuid;
    entity.AddComponent<TagComponent>(name);
    SetParent(entity, m_RootEntity);
    m_EntityMap[entity.GetUUID()] = (entt::entity)entity;
    return entity;
}

void Scene::DestroyEntity(entt::entity entity) {
    if (entity == entt::null || !m_Registry.valid(entity)) return;
    SetDirty(true);

    m_ScriptSystem.OnEntityDestroyed(entity);

    auto& node = GetComponent<SceneTreeComponent>(entity);
    if (node.parent != entt::null && m_Registry.valid(node.parent)) {
        auto& parentNode = GetComponent<SceneTreeComponent>(node.parent);
        auto it = std::find(parentNode.children.begin(), parentNode.children.end(), entity);
        if (it != parentNode.children.end()) parentNode.children.erase(it);
        auto uuidIt = std::find(parentNode.childrenUUIDs.begin(), parentNode.childrenUUIDs.end(), GetComponent<UUIDComponent>(entity).uuid);
        if (uuidIt != parentNode.childrenUUIDs.end()) parentNode.childrenUUIDs.erase(uuidIt);
    }

    auto childrenCopy = node.children;
    for (auto child : childrenCopy) 
        DestroyEntity(child);

    if (HasComponent<MeshRendererComponent>(entity)) GetComponent<MeshRendererComponent>(entity).Destroy();
    m_EntityMap.erase(GetComponent<UUIDComponent>(entity).uuid);
    m_Registry.destroy(entity);
}

void Scene::DestroyEntity(Entity& entity) {
    DestroyEntity(entity.GetHandle());
}

void Scene::QueueDestroyEntity(Entity& entity)
{
    QueueDestroyEntity(entity.GetHandle());
}

void Scene::QueueDestroyEntity(entt::entity entity)
{
    if (!m_isUpdating)
        DestroyEntity(entity);
    else
        m_pendingDestroys.push_back(entity);
}

void Scene::Update()
{
    m_isUpdating = true;

    if (m_State == SceneState::PLAY)
    {
        OnUpdate(Time::GetDeltaTime());
    }

    if (m_Environment.Sky_Mode == SkyMode::DynamicSky)
    {
        float dt = Time::GetDeltaTime();
        float nextElapsed = m_Environment.DynamicSky_State.elapsedTime + dt;
        if (m_State == SceneState::PLAY && m_Environment.DynamicSky.autoAdvanceTime && m_Environment.DynamicSky.dayLengthSeconds > 0.01f)
        {
            m_Environment.DynamicSky.timeOfDay = std::fmod(
                m_Environment.DynamicSky.timeOfDay + (24.0f / m_Environment.DynamicSky.dayLengthSeconds) * dt,
                24.0f
            );
        }

        m_Environment.DynamicSky_State = DynamicSky::ComputeState(m_Environment.DynamicSky, nextElapsed);

        if (m_Environment.DynamicSky.syncDirectionalLight)
        {
            auto lightView = m_Registry.view<DirectionalLightComponent, TransformComponent>();
            for (auto e : lightView)
            {
                if (!IsEntityActive(e))
                    continue;

                auto& light = lightView.get<DirectionalLightComponent>(e);
                auto& transform = lightView.get<TransformComponent>(e);
                light.color = m_Environment.DynamicSky_State.activeLightColor;
                light.intensity = m_Environment.DynamicSky_State.activeLightIntensity;

                glm::vec3 dir = glm::normalize(m_Environment.DynamicSky_State.activeLightDirection);
                glm::vec3 up = (std::abs(dir.y) > 0.99f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
                transform.SetRotation(glm::quatLookAt(dir, up));
                break;
            }
        }

        if (m_Environment.DynamicSky.syncFogColor)
        {
            m_Environment.Fog_Color = m_Environment.DynamicSky_State.horizonFogColor;
            m_Environment.VolumetricFog_Color = m_Environment.DynamicSky_State.horizonFogColor;
        }
    }

    m_TransformSystem.Update();
    m_PhysicsSystem.Update();
    m_CameraSystem.Update();
    m_AudioSystem.Update(Time::GetDeltaTime());
    m_ParticleSystem.Update(Time::GetDeltaTime());
    m_AnimationSystem.Update(Time::GetDeltaTime());
    m_NavigationSystem.Update(Time::GetDeltaTime());

    m_isUpdating = false;
    FlushDestroyQueue();
}
void Scene::FixedUpdate()
{
    m_isUpdating = true;

    if (m_State == SceneState::PLAY)
    {
        OnFixedUpdate(Time::GetFixedDeltaTime());
    }

    m_isUpdating = false;
    FlushDestroyQueue();
}

void Scene::LateUpdate()
{
    m_isUpdating = true;

    if (m_State == SceneState::PLAY)
    {
        OnLateUpdate(Time::GetDeltaTime());
    }

    m_isUpdating = false;
    FlushDestroyQueue();
}

entt::registry& Scene::GetRegistry() { return m_Registry; }

Entity rv::Scene::GetEntityByName(const std::string& name)
{
    auto view = m_Registry.view<TagComponent>();

    for (auto entityHandle : view) {
        Entity e(entityHandle, this);
        if (e.GetName() == name)
            return e;
    }

    return Entity{};
}

bool Scene::IsEntitySelfActive(entt::entity entity)
{
    if (entity == entt::null || !m_Registry.valid(entity))
        return false;

    if (const auto* tree = m_Registry.try_get<SceneTreeComponent>(entity))
        return tree->isSelfActive;

    return true;
}

bool Scene::IsEntityActive(entt::entity entity)
{
    if (entity == entt::null || !m_Registry.valid(entity))
        return false;

    if (const auto* tree = m_Registry.try_get<SceneTreeComponent>(entity))
        return tree->isEffectiveActive;

    return true;
}

void Scene::PropagateActiveState(entt::entity entity, bool parentEffectiveActive)
{
    if (entity == entt::null || !m_Registry.valid(entity))
        return;

    auto* tree = m_Registry.try_get<SceneTreeComponent>(entity);
    if (!tree)
        return;

    bool oldEffective = tree->isEffectiveActive;
    bool newEffective = (entity == m_RootEntity) ? true : (parentEffectiveActive && tree->isSelfActive);
    tree->isEffectiveActive = newEffective;

    if (oldEffective != newEffective)
    {
        m_ScriptSystem.OnEntityActivationChanged(entity, newEffective);
    }

    for (entt::entity child : tree->children)
    {
        if (m_Registry.valid(child))
            PropagateActiveState(child, newEffective);
    }
}

void Scene::SetEntityActive(entt::entity entity, bool active)
{
    if (entity == entt::null || !m_Registry.valid(entity))
        return;

    auto* tree = m_Registry.try_get<SceneTreeComponent>(entity);
    if (!tree || tree->isSelfActive == active)
        return;

    tree->isSelfActive = active;
    SetDirty(true);

    bool parentEffectiveActive = true;
    if (tree->parent != entt::null && tree->parent != m_RootEntity && m_Registry.valid(tree->parent))
    {
        if (auto* parentTree = m_Registry.try_get<SceneTreeComponent>(tree->parent))
            parentEffectiveActive = parentTree->isEffectiveActive;
    }

    PropagateActiveState(entity, parentEffectiveActive);
}


void Scene::SetParent(entt::entity child, entt::entity parent)
{
    SetDirty(true);
    m_TransformSystem.SetParent(child, parent);

    bool parentEffectiveActive = true;
    if (parent != entt::null && parent != m_RootEntity && m_Registry.valid(parent))
    {
        if (auto* parentTree = m_Registry.try_get<SceneTreeComponent>(parent))
            parentEffectiveActive = parentTree->isEffectiveActive;
    }
    PropagateActiveState(child, parentEffectiveActive);
}

void Scene::SetParentKeepLocal(entt::entity child, entt::entity parent)
{
    SetDirty(true);
    m_TransformSystem.SetParentKeepLocal(child, parent);

    bool parentEffectiveActive = true;
    if (parent != entt::null && parent != m_RootEntity && m_Registry.valid(parent))
    {
        if (auto* parentTree = m_Registry.try_get<SceneTreeComponent>(parent))
            parentEffectiveActive = parentTree->isEffectiveActive;
    }
    PropagateActiveState(child, parentEffectiveActive);
}

void Scene::RemoveParent(entt::entity child)
{
    SetDirty(true);
    m_TransformSystem.RemoveParent(child);
    PropagateActiveState(child, true);
}

Entity Scene::Instantiate(const AssetUUID& prefabUUID)
{
    return Instantiate(prefabUUID, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), entt::null);
}

Entity Scene::Instantiate(const AssetUUID& prefabUUID, const glm::vec3& position, const glm::quat& rotation, entt::entity parent, const json& overrides)
{
    SetDirty(true);
    AssetUUID actualPrefabUUID = prefabUUID;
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
                LOG_WARN("[Scene::Instantiate] Prefab UUID '{}' mapped to model file '{}'. Resolving to companion prefab '{}' ({})",
                    prefabUUID.ToString(), path.string(), candidateMeta.uuid.ToString(), candidate.string());
                actualPrefabUUID = candidateMeta.uuid;
            }
        }
    }
    else if (path.empty())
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
                        LOG_WARN("[Scene::Instantiate] Auto-healed broken prefab reference '{}' -> Resolved to '{}' ({})",
                            prefabUUID.ToString(), healed.ToString(), reg.GetPath(healed).string());
                        actualPrefabUUID = healed;
                        break;
                    }
                }
            }
        }
    }

    Ref<PrefabAsset> prefab = AssetManager::Get().GetAsset<PrefabAsset>(actualPrefabUUID);
    if (!prefab || !prefab->IsValid())
    {
        LOG_ERROR("[Scene::Instantiate] Prefab not found: {}", prefabUUID.ToString());
        return Entity{};
    }

    json prefabJson;
    try { prefabJson = json::parse(prefab->GetJSON()); }
    catch (const json::exception& e)
    {
        LOG_ERROR("[Scene::Instantiate] JSON parse error: {}", e.what());
        return Entity{};
    }

    if (!prefabJson.contains("Entities") || !prefabJson["Entities"].is_array() || prefabJson["Entities"].empty())
    {
        LOG_ERROR("[Scene::Instantiate] No Entities in prefab: {}", prefabUUID.ToString());
        return Entity{};
    }

    if (overrides.is_array() && !overrides.empty())
    {
        json sanitizedOverrides = json::array();
        for (const auto& op : overrides)
        {
            if (!op.is_object()) continue;
            std::string opType = op.value("op", "");
            std::string opPath = op.value("path", "");
            if (opType.empty() || opPath.empty()) continue;

            try {
                json::json_pointer ptr(opPath);
                if (opType == "remove")
                {
                    if (!prefabJson["Entities"].contains(ptr))
                    {
                        continue;
                    }
                }
                else if (opType == "replace")
                {
                    if (!prefabJson["Entities"].contains(ptr))
                    {
                        json opCopy = op;
                        opCopy["op"] = "add";
                        sanitizedOverrides.push_back(opCopy);
                        continue;
                    }
                }
            } catch (...) {
            }

            sanitizedOverrides.push_back(op);
        }

        if (!sanitizedOverrides.empty())
        {
            try {
                prefabJson["Entities"] = prefabJson["Entities"].patch(sanitizedOverrides);
            } catch (const json::exception& e) {
                LOG_WARN("[Scene::Instantiate] Full patch failed ({}), applying operations individually...", e.what());
                for (const auto& op : sanitizedOverrides)
                {
                    try {
                        json singlePatch = json::array({ op });
                        prefabJson["Entities"] = prefabJson["Entities"].patch(singlePatch);
                    } catch (const json::exception& opErr) {
                        LOG_WARN("[Scene::Instantiate] Failed override op {}: {}", op.value("path", ""), opErr.what());
                    }
                }
            }
        }
    }

    std::unordered_map<EntityUUID, entt::entity> oldToNewEntity;
    Entity rootEntity;

    for (auto& entityJson : prefabJson["Entities"])
    {
        Entity e = CreateEntityRaw();
        entt::entity handle = e.GetHandle();

        EntityUUID oldUUID = entityJson.contains("UUID") ? entityJson["UUID"].get<EntityUUID>() : 0;
        EntityUUID newUUID = EntityUUIDGenerator::GeneratePersistent();
        e.GetComponent<UUIDComponent>().uuid = newUUID;
        m_EntityMap[newUUID] = handle;

        if (oldUUID != 0)
            oldToNewEntity[oldUUID] = handle;

        SceneSerializer::DeserializeEntityComponents(*this, handle, entityJson);

        if (!e.HasComponent<TagComponent>())
            e.AddComponent<TagComponent>("Entity");

        if (entityJson.contains("_isRoot") && entityJson["_isRoot"] == true)
            rootEntity = e;
    }

    entt::entity defaultParent = (parent != entt::null && m_Registry.valid(parent)) ? parent : m_RootEntity;

    for (auto& [oldUUID, handle] : oldToNewEntity)
    {
        auto& tree = GetComponent<SceneTreeComponent>(handle);

        if (tree.parentUUID != 0 && oldToNewEntity.contains(tree.parentUUID))
        {
            entt::entity newParent = oldToNewEntity[tree.parentUUID];
            SetParentKeepLocal(handle, newParent);
        }
        else
        {
            SetParentKeepLocal(handle, defaultParent);

            if (rootEntity.GetHandle() == entt::null)
                rootEntity = Entity(handle, this);
        }
    }

    if (rootEntity.GetHandle() != entt::null)
    {
        auto& tc = GetComponent<TransformComponent>(rootEntity.GetHandle());
        tc.SetPosition(position);
        tc.SetRotation(rotation);
        tc.SetDirty();

        auto& pc = AddComponent<PrefabComponent>(rootEntity.GetHandle(), actualPrefabUUID);
        if (overrides.is_array() && !overrides.empty())
        {
            pc.SetOverrides(overrides);
        }
    }

    m_TransformSystem.Update();
    return rootEntity;
}

unsigned int Scene::CountEntitiesRecursively(entt::entity& rootEntity)
{
    unsigned int count = 0;
    if (HasComponent<SceneTreeComponent>(rootEntity))
    {
        auto& children = GetComponent<SceneTreeComponent>(rootEntity).children;
        for (auto child : children)
            count += CountEntitiesRecursively(child);
    }

    return count;
}

void Scene::MoveChildOrder(entt::entity source, entt::entity target, bool insertBefore)
{
    if (source == entt::null || target == entt::null || source == target) return;
    if (!m_Registry.valid(source) || !m_Registry.valid(target)) return;
    SetDirty(true);

    auto& sourceTree = GetComponent<SceneTreeComponent>(source);
    auto& targetTree = GetComponent<SceneTreeComponent>(target);

    entt::entity targetParent = targetTree.parent != entt::null ? targetTree.parent : m_RootEntity;
    if (sourceTree.parent != targetParent)
    {
        SetParent(source, targetParent);
    }

    auto& parentTree = GetComponent<SceneTreeComponent>(targetParent);
    auto& children = parentTree.children;
    auto& childrenUUIDs = parentTree.childrenUUIDs;

    EntityUUID sourceUUID = GetComponent<UUIDComponent>(source).uuid;

    std::erase(children, source);
    std::erase(childrenUUIDs, sourceUUID);

    auto it = std::find(children.begin(), children.end(), target);
    if (it != children.end())
    {
        size_t index = std::distance(children.begin(), it);
        if (!insertBefore)
        {
            index++;
        }

        if (index >= children.size())
        {
            children.push_back(source);
            childrenUUIDs.push_back(sourceUUID);
        }
        else
        {
            children.insert(children.begin() + index, source);
            childrenUUIDs.insert(childrenUUIDs.begin() + index, sourceUUID);
        }
    }
    else
    {
        children.push_back(source);
        childrenUUIDs.push_back(sourceUUID);
    }
}

Entity Scene::DuplicateEntity(entt::entity entityHandle)
{
    SetDirty(true);
    return SceneSerializer::CloneEntity(*this, entityHandle);
}

Entity Scene::DuplicateEntity(Entity entity)
{
    return DuplicateEntity(entity.GetHandle());
}

uint32_t Scene::BakeAllReflectionProbes()
{
    m_TransformSystem.Update();
    auto probeView = m_Registry.view<TransformComponent, ReflectionProbeComponent>();
    uint32_t activeProbeCount = 0;
    for (auto e : probeView)
    {
        if (IsEntityActive(e))
        {
            m_Registry.get<ReflectionProbeComponent>(e).isDirty = true;
            activeProbeCount++;
        }
    }

    if (activeProbeCount > 0)
    {
        ReflectionProbeManager::Get().BakeAllDirtyProbes(*this);
        LOG_INFO("[Scene] Baked all active reflection probes ({})", activeProbeCount);
    }
    return activeProbeCount;
}

uint32_t Scene::BakeStaticShadows()
{
    m_TransformSystem.Update();
    uint32_t count = 0;

    for (auto e : m_Registry.view<DirectionalLightComponent>())
    {
        auto& l = m_Registry.get<DirectionalLightComponent>(e);
        if (l.castShadows && l.staticShadow)
        {
            l.shadowDirty = true;
            l.hasBakedShadow = false;
            count++;
        }
    }

    for (auto e : m_Registry.view<PointLightComponent>())
    {
        auto& l = m_Registry.get<PointLightComponent>(e);
        if (l.castShadows && l.staticShadow)
        {
            l.shadowDirty = true;
            count++;
        }
    }

    for (auto e : m_Registry.view<SpotLightComponent>())
    {
        auto& l = m_Registry.get<SpotLightComponent>(e);
        if (l.castShadows && l.staticShadow)
        {
            l.shadowDirty = true;
            count++;
        }
    }

    if (count > 0)
    {
        LOG_INFO("[Scene] Baked static shadows for {} lights", count);
    }

    return count;
}

void Scene::BakeEnvironment()
{
    m_TransformSystem.Update();
    BakeStaticShadows();
    BakeAllReflectionProbes();
}
