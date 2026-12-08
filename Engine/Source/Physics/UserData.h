#pragma once
#include <cstdint>
#include <deque>
#include <vector>
#include "entt/entt.h"
#include "CollisionFilter.h"

namespace rv::Physics {

struct UserData
{
	CollisionFilter filter;
	entt::entity entity = entt::null;
};

class UserDataPool
{
public:
	UserData* Allocate(const CollisionFilter& filter, entt::entity entity)
	{
		UserData* ptr = nullptr;
		if (!m_FreeList.empty())
		{
			ptr = m_FreeList.back();
			m_FreeList.pop_back();
		}
		else
		{
			m_Storage.emplace_back();
			ptr = &m_Storage.back();
		}
		ptr->filter = filter;
		ptr->entity = entity;
		return ptr;
	}

	void Free(UserData* ptr)
	{
		if (!ptr)
			return;
		ptr->filter = CollisionFilter{};
		ptr->entity = entt::null;
		m_FreeList.push_back(ptr);
	}

	void Clear()
	{
		m_FreeList.clear();
		m_Storage.clear();
	}

private:
	std::deque<UserData> m_Storage;
	std::vector<UserData*> m_FreeList;
};

}


