#pragma once
#include "entt/entt.h"
#include "sol/sol.hpp"
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace rv {

class Scene;

class ScriptTaskScheduler
{
public:
	using InstanceResolver = std::function<sol::table(entt::entity)>;

	uint64_t StartCoroutine(Scene& scene, bool isRunning, sol::state& lua, entt::entity owner, sol::function function);
	bool StopCoroutine(entt::entity owner, uint64_t coroutineId);
	uint64_t StartTimer(Scene& scene, bool isRunning, entt::entity owner, float seconds, sol::protected_function callback, float interval = 0.0f);
	bool CancelTimer(entt::entity owner, uint64_t timerId);
	void Advance(Scene& scene, float dt, const InstanceResolver& resolveInstance);
	void ClearForEntity(entt::entity entity);
	void Clear();

private:
	struct CoroutineTask
	{
		uint64_t id = 0;
		entt::entity owner = entt::null;
		sol::coroutine coroutine;
		float waitRemaining = 0.0f;
		bool firstResume = true;
	};

	struct TimerTask
	{
		uint64_t id = 0;
		entt::entity owner = entt::null;
		sol::protected_function callback;
		float waitRemaining = 0.0f;
		float interval = 0.0f;
	};

	uint64_t m_NextTaskId = 1;
	std::unordered_map<uint64_t, CoroutineTask> m_Coroutines;
	std::unordered_map<uint64_t, TimerTask> m_Timers;
	std::vector<uint64_t> m_ScratchTimerIds;
	std::vector<uint64_t> m_ScratchCoroutineIds;
};

}
