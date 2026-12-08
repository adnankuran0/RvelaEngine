#include "rvelapch.h"
#include "ScriptTaskScheduler.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cmath>

using namespace rv;

uint64_t ScriptTaskScheduler::StartCoroutine(Scene& scene, bool isRunning, sol::state& lua, entt::entity owner, sol::function function)
{
	if (!isRunning || !scene.GetRegistry().valid(owner) || !function.valid())
		return 0;

	sol::thread thread = sol::thread::create(lua.lua_state());
	sol::coroutine co(thread.state(), function);
	if (!co.valid())
		return 0;

	const uint64_t id = m_NextTaskId++;
	m_Coroutines.emplace(id, CoroutineTask{ id, owner, std::move(co), 0.0f, true });
	return id;
}

bool ScriptTaskScheduler::StopCoroutine(entt::entity owner, uint64_t coroutineId)
{
	auto it = m_Coroutines.find(coroutineId);
	if (it == m_Coroutines.end() || it->second.owner != owner)
		return false;

	m_Coroutines.erase(it);
	return true;
}

uint64_t ScriptTaskScheduler::StartTimer(Scene& scene, bool isRunning, entt::entity owner, float seconds, sol::protected_function callback, float interval)
{
	if (!isRunning || !scene.GetRegistry().valid(owner) || !callback.valid())
		return 0;

	if (!std::isfinite(seconds)) seconds = 0.0f;
	if (!std::isfinite(interval)) interval = 0.0f;
	seconds = std::max(seconds, 0.0f);
	interval = std::max(interval, 0.0f);
	if (interval > 0.0f)
		seconds = std::max(seconds, interval);

	const uint64_t id = m_NextTaskId++;
	m_Timers.emplace(id, TimerTask{ id, owner, std::move(callback), seconds, interval });
	return id;
}

bool ScriptTaskScheduler::CancelTimer(entt::entity owner, uint64_t timerId)
{
	auto it = m_Timers.find(timerId);
	if (it == m_Timers.end() || it->second.owner != owner)
		return false;

	m_Timers.erase(it);
	return true;
}

void ScriptTaskScheduler::Advance(Scene& scene, float dt, const InstanceResolver& resolveInstance)
{
	if (!m_Timers.empty())
	{
		m_ScratchTimerIds.clear();
		m_ScratchTimerIds.reserve(m_Timers.size());
		for (const auto& [id, timer] : m_Timers)
			m_ScratchTimerIds.push_back(id);

		for (uint64_t id : m_ScratchTimerIds)
		{
			auto it = m_Timers.find(id);
			if (it == m_Timers.end())
				continue;

			TimerTask& timer = it->second;
			if (!scene.GetRegistry().valid(timer.owner) || !scene.IsEntityActive(timer.owner))
				continue;

			timer.waitRemaining -= dt;
			if (timer.waitRemaining > 0.0f)
				continue;

			const entt::entity owner = timer.owner;
			sol::protected_function callback = timer.callback;
			if (timer.interval > 0.0f)
				timer.waitRemaining = timer.interval;
			else
				m_Timers.erase(it);

			sol::table instance = resolveInstance(owner);
			if (!instance.valid())
				continue;

			sol::protected_function_result result = callback(instance);
			if (!result.valid())
			{
				sol::error err = result;
				LOG_ERROR("Lua timer callback error: {}", err.what());
				m_Timers.erase(id);
			}
		}
	}

	if (!m_Coroutines.empty())
	{
		m_ScratchCoroutineIds.clear();
		m_ScratchCoroutineIds.reserve(m_Coroutines.size());
		for (const auto& [id, task] : m_Coroutines)
			m_ScratchCoroutineIds.push_back(id);

		for (uint64_t id : m_ScratchCoroutineIds)
		{
			auto it = m_Coroutines.find(id);
			if (it == m_Coroutines.end())
				continue;

			CoroutineTask& task = it->second;
			if (!scene.GetRegistry().valid(task.owner) || !scene.IsEntityActive(task.owner))
				continue;

			task.waitRemaining = std::max(0.0f, task.waitRemaining - dt);
			if (task.waitRemaining > 0.0f)
				continue;

			sol::table instance = resolveInstance(task.owner);
			if (!instance.valid())
			{
				m_Coroutines.erase(it);
				continue;
			}

			const entt::entity owner = task.owner;
			const bool firstResume = task.firstResume;
			sol::coroutine coroutine = task.coroutine;
			task.firstResume = false;

			sol::protected_function_result result = firstResume ? coroutine(instance) : coroutine();

			it = m_Coroutines.find(id);
			if (it == m_Coroutines.end())
				continue;

			if (!result.valid())
			{
				sol::error err = result;
				LOG_ERROR("Lua coroutine error on entity {}: {}", static_cast<uint32_t>(owner), err.what());
				m_Coroutines.erase(it);
				continue;
			}

			if (result.status() == sol::call_status::yielded)
			{
				float waitSeconds = 0.0f;
				if (result.return_count() > 0 && result.get_type() == sol::type::number)
					waitSeconds = result.get<float>();
				if (!std::isfinite(waitSeconds)) waitSeconds = 0.0f;
				it->second.waitRemaining = std::max(waitSeconds, 0.0f);
			}
			else
			{
				m_Coroutines.erase(it);
			}
		}
	}
}

void ScriptTaskScheduler::ClearForEntity(entt::entity entity)
{
	std::erase_if(m_Coroutines, [entity](const auto& entry) { return entry.second.owner == entity; });
	std::erase_if(m_Timers, [entity](const auto& entry) { return entry.second.owner == entity; });
}

void ScriptTaskScheduler::Clear()
{
	m_Coroutines.clear();
	m_Timers.clear();
}
