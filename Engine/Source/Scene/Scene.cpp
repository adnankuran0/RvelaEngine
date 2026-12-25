#include "rvelapch.h"
#include "Asset/AssetRegistry.h"
#include "Scene.h"
#include "Scene/Environment.h"
#include "SceneHierarchy.h"
#include "SceneBaker.h"
#include "SceneManager.h"
#include "PrefabUtility.h"
#include "Entity.h"
#include "Components.h"
#include "Components/AutoloadComponent.h"
#include "Systems/TransformSystem.h"
#include "Systems/CameraSystem.h"
#include "Systems/LightSystem.h"
#include "Systems/ParticleSystem.h"
#include "Script/ScriptSystem.h"
#include "Physics/PhysicsSystem.h"
#include "Audio/AudioSystem.h"
#include "Animation/AnimationSystem.h"
#include "Animation/SceneAnimationBindings.h"
#include "UI/UISystem.h"
#include "Navigation/NavigationSystem.h"
#include "Core/Time.h"
#include "Core/Log.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "Asset/AssetManager.h"
#include "Renderer/RenderLayer.h"
#include "Input/Input.h"

namespace rv {

Scene::Scene(const std::string& sceneName)
    : m_SceneName(sceneName)
    , m_Hierarchy(std::make_unique<SceneHierarchy>(*this))
    , m_TransformSystem(std::make_unique<TransformSystem>(*this))
    , m_CameraSystem(std::make_unique<CameraSystem>(*this))
    , m_ScriptSystem(std::make_unique<ScriptSystem>(*this))
    , m_LightSystem(std::make_unique<LightSystem>(*this))
    , m_PhysicsSystem(std::make_unique<PhysicsSystem>(*this))
    , m_AudioSystem(std::make_unique<AudioSystem>(*this))
    , m_ParticleSystem(std::make_unique<ParticleSystem>(*this))
    , m_AnimationSystem(std::make_unique<AnimationSystem>(*this))
    , m_UISystem(std::make_unique<UISystem>())
    , m_NavigationSystem(std::make_unique<NavigationSystem>(*this))
    , m_Environment(std::make_unique<Environment>())
{
    m_RootEntity = m_Registry.create();
    Entity entity(m_RootEntity, this);
    entity.AddComponent<TransformComponent>(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(1.0f));
    entity.AddComponent<SceneTreeComponent>();
    entity.AddComponent<TagComponent>(sceneName);
    entity.AddComponent<UUIDComponent>(EntityUUIDGenerator::Generate());
    m_EntityMap[entity.GetUUID()] = m_RootEntity;
    m_IsDirty = false;
    RegisterSceneAnimationBindings();
}

Scene::~Scene()
{
    m_Registry.clear();
}

void Scene::SetState(SceneState newState)
{
    if (newState == m_State)
        return;

    if (m_State == SceneState::PLAY && newState == SceneState::PAUSE)
    {
        m_State = newState;
        m_ScriptSystem->OnScenePaused();
        return;
    }

    if (m_State == SceneState::PAUSE && newState == SceneState::PLAY)
    {
        m_State = newState;
        m_ScriptSystem->OnSceneResumed();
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
    if (!ProjectManager::IsProjectLoaded())
        return;

    auto activeProj = ProjectManager::GetActiveProject();
    if (!activeProj)
        return;

    const auto& autoloads = activeProj->GetSettings().autoloads;
    if (autoloads.empty())
        return;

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
        if (alreadyExists)
            continue;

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

        if (!assetUUID.IsValid())
        {
            LOG_ERROR("[Autoload] Could not resolve {} asset: {}", isPrefab ? "prefab" : "script", entry.path);
            continue;
        }

        if (isPrefab)
        {
            Entity root = Instantiate(assetUUID);
            if (root.IsValid())
            {
                root.GetComponent<TagComponent>().tag = entry.name;
                root.AddComponent<AutoloadComponent>(entry.name, entry.path, true);
            }
        }
        else
        {
            Entity e = CreateEntity(entry.name);
            e.AddComponent<AutoloadComponent>(entry.name, entry.path, false);
            auto& sc = e.AddComponent<ScriptComponent>();
            sc.scriptAssetUUID = assetUUID;
        }
    }
}

void Scene::OnStart()
{
    m_TransformSystem->Update();
    InstantiateAutoloads();
    if (Engine::Get())
        Engine::Get()->GetSceneManager().RestoreAutoloadStates(*this);

    m_TransformSystem->Update(); // WHY?
    BakeEnvironment();
    m_PhysicsSystem->OnStart();
    m_ScriptSystem->OnStart();
    m_AudioSystem->OnStart();
    m_AnimationSystem->OnStart();
    m_UISystem->Init();
    m_NavigationSystem->OnStart();
}

void Scene::UpdateUI(float dt)
{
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

    glm::vec2 mousePos = inputEnabled ? Input::GetViewportMousePosition(vpW, vpH) : glm::vec2(-10000.0f);
    bool pressed = inputEnabled && Input::IsMouseButtonJustPressed(MouseCode::ButtonLeft);
    bool held = inputEnabled && Input::IsMouseButtonPressed(MouseCode::ButtonLeft);
    bool released = inputEnabled && Input::IsMouseButtonJustReleased(MouseCode::ButtonLeft);
    m_UISystem->Update(this, dt, glm::vec2(vpW, vpH), mousePos, pressed, held, released);
}

void Scene::OnUpdate(float dt)
{
    m_ScriptSystem->OnUpdate(dt);
    UpdateUI(dt);
}

void Scene::OnFixedUpdate(float dt)
{
    m_ScriptSystem->OnFixedUpdate(dt);
    m_PhysicsSystem->Step(dt);
}

void Scene::OnLateUpdate(float dt)
{
    m_ScriptSystem->OnLateUpdate(dt);
}

void Scene::OnStop()
{
    m_UISystem->Shutdown();
    m_ScriptSystem->OnStop();
    m_AudioSystem->OnStop();
    m_NavigationSystem->OnStop();
    m_PhysicsSystem->OnStop();
    m_IsChangingScene = false;
}

void Scene::Update()
{
    m_isUpdating = true;

    const float dt = Time::GetDeltaTime();
    if (m_State == SceneState::PLAY)
        OnUpdate(dt);

    if (m_State != SceneState::PAUSE)
        m_Environment->UpdateDynamicSky(*this, dt);

    m_TransformSystem->Update();
    m_PhysicsSystem->Update();
    m_CameraSystem->Update();
    m_AudioSystem->Update(dt);

    if (m_State != SceneState::PAUSE)
    {
        m_ParticleSystem->Update(dt);
        m_AnimationSystem->Update(dt);
        m_NavigationSystem->Update(dt);
    }

    m_isUpdating = false;
    FlushDestroyQueue();
}

void Scene::FixedUpdate()
{
    m_isUpdating = true;

    if (m_State == SceneState::PLAY)
        OnFixedUpdate(Time::GetFixedDeltaTime());

    m_isUpdating = false;
    FlushDestroyQueue();
}

void Scene::LateUpdate()
{
    m_isUpdating = true;

    if (m_State == SceneState::PLAY)
        OnLateUpdate(Time::GetDeltaTime());

    m_isUpdating = false;
    FlushDestroyQueue();
}

void Scene::Step()
{
    if (m_State != SceneState::PAUSE)
        return;

    m_State = SceneState::PLAY;
    const float dt = Time::GetFixedDeltaTime();

    m_isUpdating = true;

    OnUpdate(dt);
    m_Environment->UpdateDynamicSky(*this, dt);
    m_TransformSystem->Update();
    m_PhysicsSystem->Update();
    m_CameraSystem->Update();
    m_AudioSystem->Update(dt);
    m_ParticleSystem->Update(dt);
    m_AnimationSystem->Update(dt);
    m_NavigationSystem->Update(dt);

    OnFixedUpdate(dt);
    OnLateUpdate(dt);
    m_TransformSystem->UpdateWithAlpha(1.0f);

    m_isUpdating = false;
    FlushDestroyQueue();

    m_State = SceneState::PAUSE;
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

Entity Scene::CreateEntity(const std::string& name)
{
    Entity entity = CreateEntityRaw();
    entity.GetComponent<UUIDComponent>().uuid = EntityUUIDGenerator::GeneratePersistent();
    entity.AddComponent<TagComponent>(name);
    SetParent(entity, m_RootEntity);
    m_EntityMap[entity.GetUUID()] = static_cast<entt::entity>(entity);
    return entity;
}

Entity Scene::CreateEntityWithUUID(const std::string& name, EntityUUID uuid)
{
    Entity entity = CreateEntityRaw();
    entity.GetComponent<UUIDComponent>().uuid = uuid;
    entity.AddComponent<TagComponent>(name);
    SetParent(entity, m_RootEntity);
    m_EntityMap[entity.GetUUID()] = static_cast<entt::entity>(entity);
    return entity;
}

void Scene::DestroyEntity(entt::entity entity)
{
    if (entity == entt::null || !m_Registry.valid(entity))
        return;

    SetDirty(true);
    m_ScriptSystem->OnEntityDestroyed(entity);

    auto& node = GetComponent<SceneTreeComponent>(entity);
    if (node.parent != entt::null && m_Registry.valid(node.parent))
    {
        auto& parentNode = GetComponent<SceneTreeComponent>(node.parent);
        std::erase(parentNode.children, entity);
    }

    auto childrenCopy = node.children;
    for (auto child : childrenCopy)
        DestroyEntity(child);

    if (HasComponent<MeshRendererComponent>(entity))
        GetComponent<MeshRendererComponent>(entity).Destroy();

    m_EntityMap.erase(GetComponent<UUIDComponent>(entity).uuid);
    m_Registry.destroy(entity);
}

void Scene::DestroyEntity(Entity& entity)
{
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

void Scene::FlushDestroyQueue()
{
    for (entt::entity e : m_pendingDestroys)
        DestroyEntity(e);
    m_pendingDestroys.clear();
}

Entity Scene::GetEntityByName(const std::string& name)
{
    auto view = m_Registry.view<TagComponent>();
    for (auto entityHandle : view)
    {
        Entity e(entityHandle, this);
        if (e.GetName() == name)
            return e;
    }
    return Entity{};
}

void Scene::SetParent(entt::entity child, entt::entity parent)
{
    m_Hierarchy->SetParent(child, parent);
}

void Scene::SetParentKeepLocal(entt::entity child, entt::entity parent)
{
    m_Hierarchy->SetParentKeepLocal(child, parent);
}

void Scene::RemoveParent(entt::entity child)
{
    m_Hierarchy->RemoveParent(child);
}

entt::entity Scene::GetParent(entt::entity entity) const
{
    return m_Hierarchy->GetParent(entity);
}

const std::vector<entt::entity>& Scene::GetChildren(entt::entity entity) const
{
    return m_Hierarchy->GetChildren(entity);
}

void Scene::MoveChildOrder(entt::entity source, entt::entity target, bool insertBefore)
{
    m_Hierarchy->MoveChildOrder(source, target, insertBefore);
}

std::vector<entt::entity> Scene::GetRootEntities() const noexcept
{
    return m_Hierarchy->GetRootEntities();
}

bool Scene::IsEntityActive(entt::entity entity) const
{
    return m_Hierarchy->IsEntityActive(entity);
}

bool Scene::IsEntitySelfActive(entt::entity entity) const
{
    return m_Hierarchy->IsEntitySelfActive(entity);
}

void Scene::SetEntityActive(entt::entity entity, bool active)
{
    m_Hierarchy->SetEntityActive(entity, active);
}

void Scene::PropagateActiveState(entt::entity entity, bool parentEffectiveActive)
{
    m_Hierarchy->PropagateActiveState(entity, parentEffectiveActive);
}

bool Scene::IsAutoloadEntity(entt::entity entity) const
{
    return m_Hierarchy->IsAutoloadEntity(entity);
}

Entity Scene::Instantiate(const AssetUUID& prefabUUID)
{
    return PrefabUtility::Instantiate(*this, prefabUUID);
}

Entity Scene::Instantiate(const AssetUUID& prefabUUID, const glm::vec3& position, const glm::quat& rotation, entt::entity parent, const json& overrides)
{
    return PrefabUtility::Instantiate(*this, prefabUUID, position, rotation, parent, overrides);
}

Entity Scene::DuplicateEntity(entt::entity entityHandle)
{
    SetDirty(true);
    return PrefabUtility::CloneEntity(*this, entityHandle);
}

Entity Scene::DuplicateEntity(Entity entity)
{
    return DuplicateEntity(entity.GetHandle());
}

uint32_t Scene::BakeStaticShadows()
{
    return SceneBaker::BakeStaticShadows(*this);
}

uint32_t Scene::BakeAllReflectionProbes()
{
    return SceneBaker::BakeAllReflectionProbes(*this);
}

void Scene::BakeEnvironment()
{
    SceneBaker::BakeEnvironment(*this);
}

}
