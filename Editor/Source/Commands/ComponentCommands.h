#pragma once
#include "Command.h"
#include "Scene/Scene.h"
#include "Scene/EntityUUID.h"
#include "Scene/Components/UUIDComponent.h"
#include <nlohmann/json.hpp>
#include <string>
#include <type_traits>

namespace rv {

template<typename Comp, typename Enable = void>
struct ComponentStorage
{
    bool hasValue = false;
    Comp value{};

    void Capture(const Comp& src)
    {
        value = src;
        hasValue = true;
    }

    void Restore(entt::registry& reg, entt::entity target)
    {
        if (hasValue)
            reg.emplace_or_replace<Comp>(target, value);
        else
            reg.emplace_or_replace<Comp>(target);
    }
};

template<typename Comp>
struct ComponentStorage<Comp, std::enable_if_t<!std::is_copy_constructible_v<Comp>>>
{
    bool hasValue = false;

    void Capture(const Comp&)
    {
        hasValue = true;
    }

    void Restore(entt::registry& reg, entt::entity target)
    {
        reg.emplace_or_replace<Comp>(target);
    }
};

template<typename T>
class ComponentCommand : public Command
{
public:
    enum class Action { Add, Remove };

    ComponentCommand(Scene* scene, entt::entity entity, Action action, const std::string& componentName)
        : m_Scene(scene), m_Entity(entity), m_Action(action), m_ComponentName(componentName), m_FirstExecute(true)
    {
        if (m_Scene && entity != entt::null && m_Scene->GetRegistry().valid(entity))
        {
            if (m_Scene->HasComponent<UUIDComponent>(entity))
                m_UUID = m_Scene->GetComponent<UUIDComponent>(entity).uuid;

            if (m_Scene->HasComponent<T>(entity))
            {
                m_Storage.Capture(m_Scene->GetComponent<T>(entity));
            }
        }
    }

    void SetScene(Scene* scene) override { m_Scene = scene; }

    void Execute() override
    {
        if (m_FirstExecute)
        {
            m_FirstExecute = false;
            if (m_Action == Action::Add && !m_Storage.hasValue)
            {
                entt::entity target = GetTarget();
                if (target != entt::null && m_Scene->HasComponent<T>(target))
                {
                    m_Storage.Capture(m_Scene->GetComponent<T>(target));
                }
            }
            return;
        }

        entt::entity target = GetTarget();
        if (target == entt::null) return;

        if (m_Action == Action::Add)
        {
            m_Storage.Restore(m_Scene->GetRegistry(), target);
        }
        else
        {
            if (m_Scene->HasComponent<T>(target))
                m_Scene->GetRegistry().remove<T>(target);
        }
        m_Scene->SetDirty(true);
    }

    void Undo() override
    {
        entt::entity target = GetTarget();
        if (target == entt::null) return;

        if (m_Action == Action::Add)
        {
            if (m_Scene->HasComponent<T>(target))
                m_Scene->GetRegistry().remove<T>(target);
        }
        else
        {
            m_Storage.Restore(m_Scene->GetRegistry(), target);
        }
        m_Scene->SetDirty(true);
    }

    std::string GetName() const override
    {
        return (m_Action == Action::Add ? "Add " : "Remove ") + m_ComponentName;
    }

private:
    entt::entity GetTarget() const
    {
        if (!m_Scene) return entt::null;
        auto& reg = m_Scene->GetRegistry();
        if (m_Entity != entt::null && reg.valid(m_Entity))
        {
            if (m_UUID == 0 || (reg.any_of<UUIDComponent>(m_Entity) && reg.get<UUIDComponent>(m_Entity).uuid == m_UUID))
                return m_Entity;
        }
        if (m_UUID != 0)
        {
            auto it = m_Scene->GetUUIDEntityMap().find(m_UUID);
            if (it != m_Scene->GetUUIDEntityMap().end() && reg.valid(it->second))
                return it->second;
        }
        return entt::null;
    }

    Scene* m_Scene = nullptr;
    entt::entity m_Entity = entt::null;
    EntityUUID m_UUID = 0;
    Action m_Action;
    std::string m_ComponentName;
    ComponentStorage<T> m_Storage;
    bool m_FirstExecute = false;
};

class EntitySnapshotCommand : public Command
{
public:
    EntitySnapshotCommand(Scene* scene, entt::entity entity, const json& before, const json& after, const std::string& actionName = "Edit Property");

    void SetScene(Scene* scene) override;
    void Execute() override;
    void Undo() override;
    std::string GetName() const override;

private:
    static void ClearOptionalComponents(Scene& scene, entt::entity target);
    void Apply(const json& snapshot);

    Scene* m_Scene = nullptr;
    entt::entity m_Entity = entt::null;
    EntityUUID m_UUID = 0;
    json m_Before;
    json m_After;
    std::string m_ActionName;
    bool m_FirstExecute = false;
};

}
