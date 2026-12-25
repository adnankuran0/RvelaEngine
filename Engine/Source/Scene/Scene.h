#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <entt/entt.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>
#include "Asset/AssetUUID.h"
#include "Scene/EntityUUID.h"

namespace rv {

using json = nlohmann::json;

class Entity;
class SceneHierarchy;
class TransformSystem;
class CameraSystem;
class ScriptSystem;
class LightSystem;
class PhysicsSystem;
class AudioSystem;
class ParticleSystem;
class AnimationSystem;
class UISystem;
class NavigationSystem;
class Environment;

enum class SceneState
{
    EDIT,
    PLAY,
    PAUSE
};

class Scene
{
public:
    explicit Scene(const std::string& sceneName = "Untitled");
    ~Scene();

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    void SetState(SceneState newState);
    SceneState GetState() const noexcept { return m_State; }

    const std::string& GetPath() const noexcept { return m_ScenePath; }
    void SetPath(const std::string& path) noexcept { m_ScenePath = path; }
    const std::string& GetName() const noexcept { return m_SceneName; }
    void SetName(const std::string& name) noexcept { m_SceneName = name; }

    [[nodiscard]] bool IsDirty() const noexcept { return m_IsDirty; }
    void SetDirty(bool dirty = true) noexcept
    {
        if (dirty && (m_State != SceneState::EDIT || isLoading))
            return;
        m_IsDirty = dirty;
    }

    uint64_t GetInstanceId() const noexcept { return m_SceneInstanceId; }
    bool IsChangingScene() const noexcept { return m_IsChangingScene; }
    void SetChangingScene(bool changing) noexcept { m_IsChangingScene = changing; }

    bool isLoading = false;

    void OnStart();
    void OnUpdate(float dt);
    void OnFixedUpdate(float dt);
    void OnLateUpdate(float dt);
    void OnStop();

    void Update();
    void FixedUpdate();
    void LateUpdate();
    void Step();

    void InstantiateAutoloads();
    bool IsAutoloadEntity(entt::entity entity) const;

    uint32_t BakeStaticShadows();
    uint32_t BakeAllReflectionProbes();
    void BakeEnvironment();

    Entity CreateEntity(const std::string& name);
    Entity CreateEntityRaw();
    Entity CreateEntityWithUUID(const std::string& name, EntityUUID uuid);
    void DestroyEntity(entt::entity entity);
    void DestroyEntity(Entity& entity);
    void QueueDestroyEntity(Entity& entity);
    void QueueDestroyEntity(entt::entity entity);

    Entity Instantiate(const AssetUUID& prefabUUID);
    Entity Instantiate(
        const AssetUUID& prefabUUID,
        const glm::vec3& position,
        const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        entt::entity parent = entt::null,
        const json& overrides = json::array());
    Entity DuplicateEntity(Entity entity);
    Entity DuplicateEntity(entt::entity entityHandle);

    template<typename Component, typename... Args>
    Component& AddComponent(entt::entity entity, Args&&... args)
    {
        SetDirty(true);
        return m_Registry.emplace<Component>(entity, std::forward<Args>(args)...);
    }

    template<typename Component>
    Component& GetComponent(entt::entity entity)
    {
        return m_Registry.get<Component>(entity);
    }

    template<typename Component>
    bool HasComponent(entt::entity entity) const
    {
        return m_Registry.any_of<Component>(entity);
    }

    template<typename Component>
    bool HasComponent(Entity entity) const
    {
        return m_Registry.any_of<Component>(static_cast<entt::entity>(entity));
    }

    template<typename Component>
    void RemoveComponent(entt::entity entity)
    {
        SetDirty(true);
        m_Registry.remove<Component>(entity);
    }

    void SetParent(entt::entity child, entt::entity parent);
    void SetParentKeepLocal(entt::entity child, entt::entity parent);
    void RemoveParent(entt::entity child);
    entt::entity GetParent(entt::entity entity) const;

    template<typename Component>
    const Component* FindComponentInHierarchy(entt::entity entity, entt::entity* outOwner = nullptr) const
    {
        entt::entity current = entity;
        while (current != entt::null && m_Registry.valid(current))
        {
            if (m_Registry.all_of<Component>(current))
            {
                if (outOwner)
                    *outOwner = current;
                return &m_Registry.get<Component>(current);
            }
            current = GetParent(current);
        }
        return nullptr;
    }
    const std::vector<entt::entity>& GetChildren(entt::entity entity) const;
    void MoveChildOrder(entt::entity source, entt::entity target, bool insertBefore);
    [[nodiscard]] std::vector<entt::entity> GetRootEntities() const noexcept;

    bool IsEntityActive(entt::entity entity) const;
    bool IsEntitySelfActive(entt::entity entity) const;
    void SetEntityActive(entt::entity entity, bool active);
    void PropagateActiveState(entt::entity entity, bool parentEffectiveActive);

    entt::registry& GetRegistry() noexcept { return m_Registry; }
    const entt::registry& GetRegistry() const noexcept { return m_Registry; }
    std::unordered_map<EntityUUID, entt::entity>& GetUUIDEntityMap() noexcept { return m_EntityMap; }

    [[nodiscard]] const entt::entity& GetRootEntity() const noexcept { return m_RootEntity; }
    [[nodiscard]] entt::entity GetEntityByUUID(const EntityUUID& uuid) const
    {
        auto it = m_EntityMap.find(uuid);
        return it != m_EntityMap.end() ? it->second : entt::null;
    }
    Entity GetEntityByName(const std::string& name);

    SceneHierarchy& GetHierarchy() noexcept { return *m_Hierarchy; }
    const SceneHierarchy& GetHierarchy() const noexcept { return *m_Hierarchy; }

    TransformSystem& GetTransformSystem() noexcept { return *m_TransformSystem; }
    CameraSystem& GetCameraSystem() noexcept { return *m_CameraSystem; }
    ScriptSystem& GetScriptSystem() noexcept { return *m_ScriptSystem; }
    LightSystem& GetLightSystem() noexcept { return *m_LightSystem; }
    PhysicsSystem& GetPhysicsSystem() noexcept { return *m_PhysicsSystem; }
    AudioSystem& GetAudioSystem() noexcept { return *m_AudioSystem; }
    ParticleSystem& GetParticleSystem() noexcept { return *m_ParticleSystem; }
    AnimationSystem& GetAnimationSystem() noexcept { return *m_AnimationSystem; }
    UISystem& GetUISystem() noexcept { return *m_UISystem; }
    NavigationSystem& GetNavigationSystem() noexcept { return *m_NavigationSystem; }
    Environment& GetEnvironment() noexcept { return *m_Environment; }

private:
    void FlushDestroyQueue();
    void UpdateUI(float dt);

private:
    friend class Entity;

    SceneState m_State = SceneState::EDIT;
    bool m_IsDirty = false;
    bool m_IsChangingScene = false;
    bool m_isUpdating = false;

    std::string m_SceneName;
    std::string m_ScenePath;

    entt::registry m_Registry;
    entt::entity m_RootEntity{ entt::null };
    std::unordered_map<EntityUUID, entt::entity> m_EntityMap;
    std::vector<entt::entity> m_pendingDestroys;

    std::unique_ptr<SceneHierarchy> m_Hierarchy;
    std::unique_ptr<TransformSystem> m_TransformSystem;
    std::unique_ptr<CameraSystem> m_CameraSystem;
    std::unique_ptr<ScriptSystem> m_ScriptSystem;
    std::unique_ptr<LightSystem> m_LightSystem;
    std::unique_ptr<PhysicsSystem> m_PhysicsSystem;
    std::unique_ptr<AudioSystem> m_AudioSystem;
    std::unique_ptr<ParticleSystem> m_ParticleSystem;
    std::unique_ptr<AnimationSystem> m_AnimationSystem;
    std::unique_ptr<UISystem> m_UISystem;
    std::unique_ptr<NavigationSystem> m_NavigationSystem;

    std::unique_ptr<Environment> m_Environment;

    static inline std::atomic<uint64_t> s_NextSceneInstanceId{ 1 };
    uint64_t m_SceneInstanceId = s_NextSceneInstanceId++;
};

}
