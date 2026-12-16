#pragma once
#include "sol/sol.hpp"
#include "entt/entt.h"
#include "ScriptEngine.h"
#include "ScriptInstance.h"
#include "ScriptSignalBus.h"
#include "ScriptTaskScheduler.h"
#include "Tween.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace rv::Physics {
struct CollisionInfo;
struct Collision;
}

namespace rv {

struct ScriptComponent;
class Scene;

class ScriptSystem
{
public:
	ScriptSystem(Scene& scene);

	void OnStart();
	void OnUpdate(float dt);
	void OnFixedUpdate(float dt);
	void OnLateUpdate(float dt);
	void OnStop();
	void OnScenePaused();
	void OnSceneResumed();
	void OnEntityActivationChanged(entt::entity entity, bool active);
	void OnEntityDestroyed(entt::entity entity);

	uint64_t ConnectSignal(entt::entity source, const std::string& signalName, entt::entity target, const std::string& methodName);
	bool DisconnectSignal(entt::entity source, uint64_t connectionId);
	bool EmitSignal(entt::entity source, const std::string& signalName, const std::vector<sol::object>& args);

	void BindLuaScript(ScriptComponent& sc, entt::entity e);
	sol::table GetScriptInstance(entt::entity entity) const;
	void MarkRuntimeInitialized(entt::entity entity);
	sol::state& GetLuaState() { return m_ScriptEngine.GetState(); }
	bool EmitBuiltinSignal(entt::entity source, const std::string& signalName, const std::vector<sol::object>& args = {});

private:
	void InitScriptBaseTable();
	void CacheInstanceCallbacks(ScriptInstance& instance);
	void ApplyScriptProperties(const ScriptComponent& sc, sol::table& instance);

	void DispatchCollisionEvents();
	void DispatchAnimationEvents();
	void DispatchAudioEvents();
	void BindSerializedSignalConnections(entt::entity targetEntity);
	void EnsureScriptInitialized(ScriptComponent& sc, entt::entity entity);
	void InvokeLifecycleCallback(ScriptInstance& instance, sol::protected_function& callback, const char* callbackName);
	Physics::CollisionInfo BuildCollisionInfo(const Physics::Collision& collision, entt::entity otherEntity, bool isTrigger);

	ScriptInstance* FindInstance(entt::entity entity);
	const ScriptInstance* FindInstance(entt::entity entity) const;

	ScriptEngine m_ScriptEngine;
	ScriptSignalBus m_SignalBus;
	ScriptTaskScheduler m_TaskScheduler;
	TweenManager m_TweenManager;
	Scene& m_Scene;

	sol::table m_ScriptBaseTable;
	std::unordered_map<entt::entity, ScriptInstance> m_Instances;

	bool m_IsRunning = false;
	bool m_IsReady = false;
};

}
