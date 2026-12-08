#pragma once

#include <cassert>
#include "Scene/Scene.h"
#include "Scene/EntityUUID.h"
#include "Scene/Components/UUIDComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "entt/entt.h"

namespace rv {

class Entity
{
public:
	Entity() = default;
	Entity(entt::entity handle, Scene* scene);
	Entity(const Entity& other) = default;

	template<typename T, typename... Args>
	T& AddComponent(Args&&... args)
	{
		assert(m_Scene != nullptr && "Entity::AddComponent called on an Entity with null Scene");
		m_Scene->SetDirty(true);
		return m_Scene->GetRegistry().emplace<T>(m_EntityHandle, std::forward<Args>(args)...);
	}

	template<typename T, typename... Args>
	T& AddOrReplaceComponent(Args&&... args)
	{
		assert(m_Scene != nullptr && "Entity::AddOrReplaceComponent called on an Entity with null Scene");
		m_Scene->SetDirty(true);
		return m_Scene->GetRegistry().emplace_or_replace<T>(m_EntityHandle, std::forward<Args>(args)...);
	}

	template<typename T>
	T& GetComponent() const
	{
		assert(m_Scene != nullptr && "Entity::GetComponent called on an Entity with null Scene");
		return m_Scene->GetRegistry().get<T>(m_EntityHandle);
	}

	template<typename T>
	bool HasComponent() const
	{
		if (!m_Scene || m_EntityHandle == entt::null)
			return false;
		return m_Scene->GetRegistry().try_get<T>(m_EntityHandle) != nullptr;
	}

	template<typename T>
	void RemoveComponent()
	{
		if (!m_Scene || m_EntityHandle == entt::null)
			return;
		m_Scene->SetDirty(true);
		m_Scene->GetRegistry().remove<T>(m_EntityHandle);
	}

	EntityUUID GetUUID() const
	{
		return GetComponent<UUIDComponent>().uuid;
	}

	operator bool() const { return m_EntityHandle != entt::null; }
	operator entt::entity() const { return m_EntityHandle; }
	operator uint32_t() const { return static_cast<uint32_t>(m_EntityHandle); }

	const std::string& GetName() const { return GetComponent<TagComponent>().tag; }
	void SetName(const std::string& name)
	{
		if (!m_Scene || m_EntityHandle == entt::null)
			return;
		m_Scene->SetDirty(true);
		GetComponent<TagComponent>().tag = name;
	}

	entt::entity GetHandle() const noexcept { return m_EntityHandle; }
	Scene* GetScene() const noexcept { return m_Scene; }
	bool IsValid() const { return m_EntityHandle != entt::null && m_Scene != nullptr && m_Scene->GetRegistry().valid(m_EntityHandle); }

	bool IsActive() const { return m_Scene ? m_Scene->IsEntityActive(m_EntityHandle) : false; }
	bool IsSelfActive() const { return m_Scene ? m_Scene->IsEntitySelfActive(m_EntityHandle) : false; }
	void SetActive(bool active) { if (m_Scene) m_Scene->SetEntityActive(m_EntityHandle, active); }

	void SetParent(const Entity& parent)
	{
		if (m_Scene)
			m_Scene->SetParent(m_EntityHandle, parent);
	}

	Entity GetParent() const
	{
		if (!m_Scene || m_EntityHandle == entt::null)
			return Entity{};
		auto parentHandle = m_Scene->GetParent(m_EntityHandle);
		if (parentHandle != entt::null && m_Scene->GetRegistry().valid(parentHandle))
			return Entity(parentHandle, m_Scene);
		return Entity{};
	}

	Entity FindChild(const std::string& childName) const
	{
		if (!m_Scene || m_EntityHandle == entt::null)
			return Entity{};
		if (HasComponent<SceneTreeComponent>())
		{
			const auto& children = GetComponent<SceneTreeComponent>().children;
			for (auto childHandle : children)
			{
				Entity childEntity(childHandle, m_Scene);
				if (childEntity.GetName() == childName)
					return childEntity;
			}
		}
		return Entity{};
	}

	bool operator==(const Entity& other) const
	{
		return m_EntityHandle == other.m_EntityHandle && m_Scene == other.m_Scene;
	}

	bool operator!=(const Entity& other) const
	{
		return !(*this == other);
	}

	bool operator<(const Entity& other) const
	{
		if (m_EntityHandle != other.m_EntityHandle)
			return m_EntityHandle < other.m_EntityHandle;
		return m_Scene < other.m_Scene;
	}

private:
	entt::entity m_EntityHandle{ entt::null };
	Scene* m_Scene = nullptr;
};

}
