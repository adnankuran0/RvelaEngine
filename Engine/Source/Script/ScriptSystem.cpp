#include "rvelapch.h"
#include "ScriptSystem.h"
#include "ScriptPropertyRegistry.h"
#include "Scene/Components/ScriptComponent.h"
#include "Scene/Components/AutoloadComponent.h"
#include "Scene/Entity.h"
#include "Physics/PhysicsSystem.h"
#include "Physics/CollisionInfo.h"
#include "Audio/AudioSystem.h"
#include "Animation/AnimationSystem.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/ScriptAsset.h"
#include "sol/variadic_args.hpp"
#include <cmath>

using namespace rv;

static entt::entity ExtractEntityFromSelf(const sol::table& self)
{
	sol::object entityObj = self["entity"];
	if (entityObj.valid() && entityObj.is<Entity>())
		return entityObj.as<Entity>().GetHandle();
	return entt::null;
}

ScriptSystem::ScriptSystem(Scene& scene) : m_Scene(scene)
{
	m_TweenManager.SetScene(&m_Scene);
	m_ScriptEngine.Init();
	InitScriptBaseTable();
}

void ScriptSystem::InitScriptBaseTable()
{
	sol::state& lua = m_ScriptEngine.GetState();
	m_ScriptBaseTable = lua.create_table();

	m_ScriptBaseTable["EmitSignal"] = [this](sol::table self, const std::string& signalName, sol::variadic_args va)
	{
		entt::entity e = ExtractEntityFromSelf(self);
		std::vector<sol::object> args;
		args.reserve(va.size());
		for (auto arg : va)
			args.push_back(arg.get<sol::object>());
		return EmitSignal(e, signalName, args);
	};

	m_ScriptBaseTable["StartCoroutine"] = [this](sol::table self, sol::function function)
	{
		entt::entity e = ExtractEntityFromSelf(self);
		return m_TaskScheduler.StartCoroutine(m_Scene, m_IsRunning, m_ScriptEngine.GetState(), e, std::move(function));
	};

	m_ScriptBaseTable["StopCoroutine"] = [this](sol::table self, uint64_t coroutineId)
	{
		return m_TaskScheduler.StopCoroutine(ExtractEntityFromSelf(self), coroutineId);
	};

	m_ScriptBaseTable["StartTimer"] = [this](sol::table self, float seconds, sol::protected_function callback)
	{
		return m_TaskScheduler.StartTimer(m_Scene, m_IsRunning, ExtractEntityFromSelf(self), seconds, std::move(callback));
	};

	m_ScriptBaseTable["StartRepeatingTimer"] = [this](sol::table self, float interval, sol::protected_function callback)
	{
		if (!std::isfinite(interval) || interval <= 0.0f)
			return uint64_t{ 0 };
		return m_TaskScheduler.StartTimer(m_Scene, m_IsRunning, ExtractEntityFromSelf(self), interval, std::move(callback), interval);
	};

	m_ScriptBaseTable["CancelTimer"] = [this](sol::table self, uint64_t timerId)
	{
		return m_TaskScheduler.CancelTimer(ExtractEntityFromSelf(self), timerId);
	};

	m_ScriptBaseTable["TweenPosition"] = [this](sol::table self, const glm::vec3& target, float duration)
	{
		return m_TweenManager.CreatePositionTween(ExtractEntityFromSelf(self), target, duration);
	};

	m_ScriptBaseTable["TweenRotation"] = [this](sol::table self, sol::object target, float duration)
	{
		return m_TweenManager.CreateRotationTween(ExtractEntityFromSelf(self), target, duration);
	};

	m_ScriptBaseTable["TweenScale"] = [this](sol::table self, const glm::vec3& target, float duration)
	{
		return m_TweenManager.CreateScaleTween(ExtractEntityFromSelf(self), target, duration);
	};

	m_ScriptBaseTable["TweenValue"] = [this](sol::table self, sol::object from, sol::object to, float duration, sol::optional<sol::protected_function> onUpdate)
	{
		TweenValue tvFrom = TweenValue::FromLua(from);
		TweenValue tvTo = TweenValue::FromLua(to);
		sol::protected_function cb = onUpdate.has_value() ? onUpdate.value() : sol::protected_function();
		return m_TweenManager.CreateValueTween(ExtractEntityFromSelf(self), tvFrom, tvTo, duration, cb);
	};

	m_ScriptBaseTable["Tween"] = [this](sol::table self, sol::table props, float duration)
	{
		return m_TweenManager.CreateTableTween(ExtractEntityFromSelf(self), self, props, duration);
	};

	m_ScriptBaseTable["CancelTweens"] = [this](sol::table self)
	{
		m_TweenManager.CancelEntity(ExtractEntityFromSelf(self));
	};
}

ScriptInstance* ScriptSystem::FindInstance(entt::entity entity)
{
	auto it = m_Instances.find(entity);
	return it != m_Instances.end() ? &it->second : nullptr;
}

const ScriptInstance* ScriptSystem::FindInstance(entt::entity entity) const
{
	auto it = m_Instances.find(entity);
	return it != m_Instances.end() ? &it->second : nullptr;
}

sol::table ScriptSystem::GetScriptInstance(entt::entity entity) const
{
	const ScriptInstance* instance = FindInstance(entity);
	return instance ? instance->luaInstance : sol::table{};
}

void ScriptSystem::MarkRuntimeInitialized(entt::entity entity)
{
	ScriptInstance& instance = m_Instances[entity];
	instance.runtimeInitialized = true;
	instance.runtimeEnabled = true;
	instance.runtimeReady = true;
}

void ScriptSystem::CacheInstanceCallbacks(ScriptInstance& instance)
{
	instance.callbackMask = ScriptCallback_None;
	auto bind = [&](const char* name, sol::protected_function& slot, ScriptCallbackFlags flag)
	{
		sol::object obj = instance.luaInstance[name];
		if (obj.valid() && obj.get_type() == sol::type::function)
		{
			slot = obj;
			instance.callbackMask |= flag;
		}
		else
		{
			slot = sol::nil;
		}
	};

	bind("OnCreate", instance.OnCreate, ScriptCallback_OnCreate);
	bind("OnReady", instance.OnReady, ScriptCallback_OnReady);
	bind("OnUpdate", instance.OnUpdate, ScriptCallback_OnUpdate);
	bind("OnFixedUpdate", instance.OnFixedUpdate, ScriptCallback_OnFixedUpdate);
	bind("OnLateUpdate", instance.OnLateUpdate, ScriptCallback_OnLateUpdate);
	bind("OnDestroy", instance.OnDestroy, ScriptCallback_OnDestroy);
	bind("OnEnabled", instance.OnEnabled, ScriptCallback_OnEnabled);
	bind("OnDisabled", instance.OnDisabled, ScriptCallback_OnDisabled);
	bind("OnScenePaused", instance.OnScenePaused, ScriptCallback_OnScenePaused);
	bind("OnSceneResumed", instance.OnSceneResumed, ScriptCallback_OnSceneResumed);
	bind("OnCollisionEnter", instance.OnCollisionEnter, ScriptCallback_OnCollisionEnter);
	bind("OnCollisionStay", instance.OnCollisionStay, ScriptCallback_OnCollisionStay);
	bind("OnCollisionExit", instance.OnCollisionExit, ScriptCallback_OnCollisionExit);
	bind("OnTriggerEnter", instance.OnTriggerEnter, ScriptCallback_OnTriggerEnter);
	bind("OnTriggerStay", instance.OnTriggerStay, ScriptCallback_OnTriggerStay);
	bind("OnTriggerExit", instance.OnTriggerExit, ScriptCallback_OnTriggerExit);
	bind("OnAnimationEvent", instance.OnAnimationEvent, ScriptCallback_OnAnimationEvent);
	bind("OnAnimationStarted", instance.OnAnimationStarted, ScriptCallback_OnAnimationStart);
	bind("OnAnimationFinished", instance.OnAnimationFinished, ScriptCallback_OnAnimationFinish);
	bind("OnAnimationLooped", instance.OnAnimationLooped, ScriptCallback_OnAnimationLoop);
	bind("OnAudioFinished", instance.OnAudioFinished, ScriptCallback_OnAudioFinished);
}

void ScriptSystem::ApplyScriptProperties(const ScriptComponent& sc, sol::table& instance)
{
	const auto& propDefs = ScriptPropertyRegistry::GetScriptPropertyDefs(sc.scriptAssetUUID);
	for (const auto& def : propDefs)
	{
		switch (def.type)
		{
		case ScriptPropertyType::Float:       instance[def.name] = def.floatVal; break;
		case ScriptPropertyType::Int:         instance[def.name] = def.intVal; break;
		case ScriptPropertyType::Bool:        instance[def.name] = def.boolVal; break;
		case ScriptPropertyType::String:      instance[def.name] = def.stringVal; break;
		case ScriptPropertyType::Vec2:        instance[def.name] = def.vec2Val; break;
		case ScriptPropertyType::Vec3:        instance[def.name] = def.vec3Val; break;
		case ScriptPropertyType::Vec4:
		case ScriptPropertyType::Color:       instance[def.name] = def.vec4Val; break;
		case ScriptPropertyType::AssetHandle: instance[def.name] = def.assetVal; break;
		case ScriptPropertyType::Entity:      instance[def.name] = def.entityVal.Resolve(m_Scene); break;
		}
	}

	for (const auto& def : propDefs)
	{
		if (!sc.propertyValues.contains(def.name))
			continue;

		const auto& val = sc.propertyValues[def.name];
		try
		{
			switch (def.type)
			{
			case ScriptPropertyType::Float:
				if (val.is_number()) instance[def.name] = val.get<float>();
				break;
			case ScriptPropertyType::Int:
				if (val.is_number_integer()) instance[def.name] = val.get<int>();
				else if (val.is_number()) instance[def.name] = static_cast<int>(val.get<float>());
				break;
			case ScriptPropertyType::Bool:
				if (val.is_boolean()) instance[def.name] = val.get<bool>();
				break;
			case ScriptPropertyType::String:
				if (val.is_string()) instance[def.name] = val.get<std::string>();
				break;
			case ScriptPropertyType::Vec2:
				if (val.is_array() && val.size() >= 2)
					instance[def.name] = glm::vec2(val[0].get<float>(), val[1].get<float>());
				break;
			case ScriptPropertyType::Vec3:
				if (val.is_array() && val.size() >= 3)
					instance[def.name] = glm::vec3(val[0].get<float>(), val[1].get<float>(), val[2].get<float>());
				break;
			case ScriptPropertyType::Vec4:
			case ScriptPropertyType::Color:
				if (val.is_array() && val.size() >= 4)
					instance[def.name] = glm::vec4(val[0].get<float>(), val[1].get<float>(), val[2].get<float>(), val[3].get<float>());
				break;
			case ScriptPropertyType::AssetHandle:
				if (val.is_string())
					instance[def.name] = AssetUUID::FromString(val.get<std::string>());
				break;
			case ScriptPropertyType::Entity:
				if (val.is_string())
				{
					const std::string& str = val.get<std::string>();
					if (str.empty())
					{
						instance[def.name] = Entity{};
					}
					else
					{
						try
						{
							EntityHandle handle;
							handle.uuid = std::stoull(str);
							instance[def.name] = handle.Resolve(m_Scene);
						}
						catch (const std::exception&)
						{
							LOG_WARN("Failed to apply script property override '{}': invalid entity UUID '{}'", def.name, str);
							instance[def.name] = Entity{};
						}
					}
				}
				else if (val.is_number_unsigned())
				{
					EntityHandle handle{ val.get<uint64_t>() };
					instance[def.name] = handle.Resolve(m_Scene);
				}
				else if (val.is_number_integer() && val.get<int64_t>() > 0)
				{
					EntityHandle handle{ static_cast<EntityUUID>(val.get<int64_t>()) };
					instance[def.name] = handle.Resolve(m_Scene);
				}
				else if (val.is_null())
				{
					instance[def.name] = Entity{};
				}
				break;
			}
		}
		catch (const std::exception& ex)
		{
			LOG_WARN("Failed to apply script property override '{}': {}", def.name, ex.what());
		}
	}
}

void ScriptSystem::BindLuaScript(ScriptComponent& sc, entt::entity e)
{
	if (!sc.scriptAssetUUID.IsValid())
		return;

	auto scriptAsset = AssetManager::Get().GetAsset<ScriptAsset>(sc.scriptAssetUUID);
	if (!scriptAsset || !scriptAsset->IsValid())
	{
		LOG_ERROR("ScriptAsset not found or invalid, UUID: {}", sc.scriptAssetUUID.ToString());
		return;
	}

	sol::state& lua = m_ScriptEngine.GetState();

	sol::load_result script = lua.load(
		scriptAsset->GetSource(),
		scriptAsset->GetScriptName()
	);

	if (!script.valid())
	{
		sol::error err = script;
		LOG_ERROR("Lua load error [{}]: {}", scriptAsset->GetScriptName(), err.what());
		return;
	}

	sol::protected_function func = script;
	sol::protected_function_result result = func();
	if (!result.valid())
	{
		sol::error err = result;
		LOG_ERROR("Lua exec error [{}]: {}", scriptAsset->GetScriptName(), err.what());
		return;
	}

	sol::table scriptTable;
	if (result.valid() && result.get_type() == sol::type::table)
		scriptTable = result;

	ScriptInstance& inst = m_Instances[e];
	inst.luaInstance = lua.create_table();

	if (scriptTable.valid())
	{
		sol::table scriptMt = lua.create_table();
		scriptMt["__index"] = m_ScriptBaseTable;
		scriptTable[sol::metatable_key] = scriptMt;

		sol::table instMt = lua.create_table();
		instMt["__index"] = scriptTable;
		inst.luaInstance[sol::metatable_key] = instMt;

		m_SignalBus.RegisterEntitySignals(e, scriptTable);
	}
	else
	{
		sol::table instMt = lua.create_table();
		instMt["__index"] = m_ScriptBaseTable;
		inst.luaInstance[sol::metatable_key] = instMt;
		m_SignalBus.RegisterEntitySignals(e, sol::table{});
	}

	inst.luaInstance["entity"] = Entity(e, &m_Scene);
	inst.luaInstance["scene"] = &m_Scene;
	inst.luaInstance["physics"] = &m_Scene.GetPhysicsSystem().GetPhysicsWorld();

	ApplyScriptProperties(sc, inst.luaInstance);
	CacheInstanceCallbacks(inst);

	if (m_Scene.HasComponent<AutoloadComponent>(e))
	{
		const auto& ac = m_Scene.GetComponent<AutoloadComponent>(e);
		lua[ac.name] = inst.luaInstance;
	}
}

void ScriptSystem::InvokeLifecycleCallback(ScriptInstance& instance, sol::protected_function& callback, const char* callbackName)
{
	if (!instance.luaInstance.valid() || !callback.valid())
		return;

	sol::protected_function_result result = callback(instance.luaInstance);
	if (!result.valid())
	{
		sol::error err = result;
		LOG_ERROR("Lua {} error: {}", callbackName, err.what());
	}
}

void ScriptSystem::EnsureScriptInitialized(ScriptComponent& sc, entt::entity entity)
{
	ScriptInstance& inst = m_Instances[entity];
	if (inst.runtimeInitialized || inst.runtimeDestroying)
		return;

	inst.runtimeInitialized = true;

	BindLuaScript(sc, entity);
	if (!inst.luaInstance.valid())
		return;

	if (inst.HasCallback(ScriptCallback_OnCreate))
		InvokeLifecycleCallback(inst, inst.OnCreate, "OnCreate");
}

void ScriptSystem::OnEntityActivationChanged(entt::entity entity, bool active)
{
	if (!m_IsRunning)
		return;

	auto* sc = m_Scene.GetRegistry().try_get<ScriptComponent>(entity);
	if (!sc)
	{
		if (active)
		{
			if (m_Scene.IsEntityActive(entity) && m_SignalBus.HasListeners(entity, "Enabled"))
				EmitBuiltinSignal(entity, "Enabled", {});
		}
		else if (m_SignalBus.HasListeners(entity, "Disabled"))
		{
			EmitBuiltinSignal(entity, "Disabled", {});
		}
		return;
	}

	ScriptInstance& inst = m_Instances[entity];
	if (inst.runtimeDestroying)
		return;

	if (active)
	{
		EnsureScriptInitialized(*sc, entity);
		if (m_Scene.IsEntityActive(entity) && inst.runtimeInitialized && !inst.runtimeEnabled)
		{
			inst.runtimeEnabled = true;
			if (inst.HasCallback(ScriptCallback_OnEnabled))
				InvokeLifecycleCallback(inst, inst.OnEnabled, "OnEnabled");
			if (m_SignalBus.HasListeners(entity, "Enabled"))
				EmitBuiltinSignal(entity, "Enabled", {});
		}
		if (m_IsReady && m_Scene.IsEntityActive(entity) && inst.runtimeInitialized && !inst.runtimeReady)
		{
			BindSerializedSignalConnections(entity);
			inst.runtimeReady = true;
			if (inst.HasCallback(ScriptCallback_OnReady))
				InvokeLifecycleCallback(inst, inst.OnReady, "OnReady");
		}
		if (m_Scene.GetState() == SceneState::PAUSE && inst.runtimeInitialized && !inst.runtimeScenePaused)
		{
			inst.runtimeScenePaused = true;
			if (inst.HasCallback(ScriptCallback_OnScenePaused))
				InvokeLifecycleCallback(inst, inst.OnScenePaused, "OnScenePaused");
		}
	}
	else if (inst.runtimeEnabled)
	{
		inst.runtimeEnabled = false;
		if (inst.HasCallback(ScriptCallback_OnDisabled))
			InvokeLifecycleCallback(inst, inst.OnDisabled, "OnDisabled");
		if (m_SignalBus.HasListeners(entity, "Disabled"))
			EmitBuiltinSignal(entity, "Disabled", {});
	}
}

void ScriptSystem::OnEntityDestroyed(entt::entity entity)
{
	ScriptInstance* inst = FindInstance(entity);
	if (!inst || !inst->runtimeInitialized || inst->runtimeDestroying)
	{
		if (!inst || !inst->runtimeDestroying)
		{
			if (m_IsRunning && m_SignalBus.HasListeners(entity, "Destroying"))
				EmitBuiltinSignal(entity, "Destroying", {});
			m_SignalBus.DisconnectForEntity(entity);
		}
		m_TaskScheduler.ClearForEntity(entity);
		m_TweenManager.CancelEntity(entity);
		if (inst && !inst->runtimeDestroying)
			m_Instances.erase(entity);
		return;
	}

	inst->runtimeDestroying = true;

	if (inst->runtimeEnabled)
	{
		inst->runtimeEnabled = false;
		if (inst->HasCallback(ScriptCallback_OnDisabled))
			InvokeLifecycleCallback(*inst, inst->OnDisabled, "OnDisabled");
		if (m_IsRunning && m_SignalBus.HasListeners(entity, "Disabled"))
			EmitBuiltinSignal(entity, "Disabled", {});
	}
	if (inst->HasCallback(ScriptCallback_OnDestroy))
		InvokeLifecycleCallback(*inst, inst->OnDestroy, "OnDestroy");
	if (m_IsRunning && m_SignalBus.HasListeners(entity, "Destroying"))
		EmitBuiltinSignal(entity, "Destroying", {});

	m_SignalBus.DisconnectForEntity(entity);
	m_TaskScheduler.ClearForEntity(entity);
	m_TweenManager.CancelEntity(entity);
	m_Instances.erase(entity);
}

uint64_t ScriptSystem::ConnectSignal(entt::entity source, const std::string& signalName, entt::entity target, const std::string& methodName)
{
	return m_SignalBus.Connect(m_Scene, m_IsRunning, source, signalName, target, methodName);
}

bool ScriptSystem::DisconnectSignal(entt::entity source, uint64_t connectionId)
{
	return m_SignalBus.Disconnect(source, connectionId);
}

bool ScriptSystem::EmitSignal(entt::entity source, const std::string& signalName, const std::vector<sol::object>& args)
{
	return m_SignalBus.Emit(m_Scene, m_IsRunning, source, signalName, args,
		[this](entt::entity target) { return GetScriptInstance(target); });
}

bool ScriptSystem::EmitBuiltinSignal(entt::entity source, const std::string& signalName, const std::vector<sol::object>& args)
{
	return m_SignalBus.EmitBuiltin(m_Scene, m_IsRunning, source, signalName, args,
		[this](entt::entity target) { return GetScriptInstance(target); });
}

void ScriptSystem::BindSerializedSignalConnections(entt::entity targetEntity)
{
	if (!m_IsRunning || !m_Scene.GetRegistry().valid(targetEntity))
		return;

	auto* sc = m_Scene.GetRegistry().try_get<ScriptComponent>(targetEntity);
	if (!sc || sc->signalConnections.empty())
		return;

	for (const auto& conn : sc->signalConnections)
	{
		if (conn.sourceEntityUUID == 0 || conn.signalName.empty() || conn.methodName.empty())
			continue;

		entt::entity sourceEntity = m_Scene.GetEntityByUUID(conn.sourceEntityUUID);
		if (sourceEntity == entt::null || !m_Scene.GetRegistry().valid(sourceEntity))
			continue;

		m_SignalBus.Connect(m_Scene, m_IsRunning, sourceEntity, conn.signalName, targetEntity, conn.methodName);
	}
}

void ScriptSystem::OnScenePaused()
{
	m_TweenManager.PauseAll();
	auto view = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : view)
	{
		ScriptInstance* inst = FindInstance(entity);
		if (!inst || !inst->runtimeInitialized || inst->runtimeScenePaused)
			continue;

		inst->runtimeScenePaused = true;
		if (inst->HasCallback(ScriptCallback_OnScenePaused))
			InvokeLifecycleCallback(*inst, inst->OnScenePaused, "OnScenePaused");
	}
}

void ScriptSystem::OnSceneResumed()
{
	m_TweenManager.ResumeAll();
	auto view = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : view)
	{
		ScriptInstance* inst = FindInstance(entity);
		if (!inst || !inst->runtimeInitialized || !inst->runtimeScenePaused)
			continue;

		inst->runtimeScenePaused = false;
		if (inst->HasCallback(ScriptCallback_OnSceneResumed))
			InvokeLifecycleCallback(*inst, inst->OnSceneResumed, "OnSceneResumed");
	}
}

void ScriptSystem::OnStart()
{
	m_IsRunning = true;
	m_IsReady = false;

	auto view = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : view)
	{
		if (!m_Scene.IsEntityActive(entity))
			continue;

		auto& sc = view.get<ScriptComponent>(entity);
		EnsureScriptInitialized(sc, entity);

		ScriptInstance* inst = FindInstance(entity);
		if (inst && m_Scene.IsEntityActive(entity) && inst->runtimeInitialized && !inst->runtimeEnabled)
		{
			inst->runtimeEnabled = true;
			if (inst->HasCallback(ScriptCallback_OnEnabled))
				InvokeLifecycleCallback(*inst, inst->OnEnabled, "OnEnabled");
			if (m_SignalBus.HasListeners(entity, "Enabled"))
				EmitBuiltinSignal(entity, "Enabled", {});
		}
	}

	auto autoloadView = m_Scene.GetRegistry().view<AutoloadComponent>();
	for (auto entity : autoloadView)
	{
		const auto& ac = autoloadView.get<AutoloadComponent>(entity);
		sol::state& lua = m_ScriptEngine.GetState();
		if (m_Scene.HasComponent<ScriptComponent>(entity))
		{
			auto& sc = m_Scene.GetComponent<ScriptComponent>(entity);
			ScriptInstance* existing = FindInstance(entity);
			if (existing && existing->runtimeReady)
				continue;

			EnsureScriptInitialized(sc, entity);
			sol::table luaInst = GetScriptInstance(entity);
			if (luaInst.valid())
				lua[ac.name] = luaInst;
			else
				lua[ac.name] = Entity(entity, &m_Scene);
		}
		else
		{
			if (lua[ac.name].valid())
				continue;
			lua[ac.name] = Entity(entity, &m_Scene);
		}
	}

	m_IsReady = true;
	auto readyView = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : readyView)
	{
		ScriptInstance* inst = FindInstance(entity);
		if (!inst || !m_Scene.IsEntityActive(entity) || !inst->runtimeInitialized || inst->runtimeReady)
			continue;

		BindSerializedSignalConnections(entity);
	}

	for (auto entity : readyView)
	{
		ScriptInstance* inst = FindInstance(entity);
		if (!inst || !m_Scene.IsEntityActive(entity) || !inst->runtimeInitialized || inst->runtimeReady)
			continue;

		inst->runtimeReady = true;
		if (inst->HasCallback(ScriptCallback_OnReady))
			InvokeLifecycleCallback(*inst, inst->OnReady, "OnReady");
	}
}

void ScriptSystem::OnUpdate(float dt)
{
	DispatchCollisionEvents();
	DispatchAnimationEvents();
	DispatchAudioEvents();
	m_TaskScheduler.Advance(m_Scene, dt, [this](entt::entity target) { return GetScriptInstance(target); });
	m_TweenManager.Update(dt);

	auto view = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : view)
	{
		if (!m_Scene.IsEntityActive(entity))
			continue;

		ScriptInstance* inst = FindInstance(entity);
		if (!inst || !inst->runtimeInitialized)
		{
			OnEntityActivationChanged(entity, true);
			inst = FindInstance(entity);
		}

		if (!inst || !m_Scene.IsEntityActive(entity))
			continue;

		if (inst->HasCallback(ScriptCallback_OnUpdate) && inst->luaInstance.valid())
		{
			sol::protected_function_result result = inst->OnUpdate(inst->luaInstance, dt);
			if (!result.valid())
			{
				sol::error err = result;
				LOG_ERROR("Lua OnUpdate error on entity {}: {}", static_cast<uint32_t>(entity), err.what());
				inst->OnUpdate = sol::nil;
				inst->callbackMask &= ~ScriptCallback_OnUpdate;
			}
		}
	}
}

void ScriptSystem::OnFixedUpdate(float dt)
{
	auto view = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : view)
	{
		if (!m_Scene.IsEntityActive(entity))
			continue;

		ScriptInstance* inst = FindInstance(entity);
		if (!inst || !inst->runtimeInitialized)
		{
			OnEntityActivationChanged(entity, true);
			inst = FindInstance(entity);
		}

		if (!inst || !m_Scene.IsEntityActive(entity))
			continue;

		if (inst->HasCallback(ScriptCallback_OnFixedUpdate) && inst->luaInstance.valid())
		{
			sol::protected_function_result result = inst->OnFixedUpdate(inst->luaInstance, dt);
			if (!result.valid())
			{
				sol::error err = result;
				LOG_ERROR("Lua OnFixedUpdate error on entity {}: {}", static_cast<uint32_t>(entity), err.what());
				inst->OnFixedUpdate = sol::nil;
				inst->callbackMask &= ~ScriptCallback_OnFixedUpdate;
			}
		}
	}
}

void ScriptSystem::OnLateUpdate(float dt)
{
	auto view = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : view)
	{
		if (!m_Scene.IsEntityActive(entity))
			continue;

		ScriptInstance* inst = FindInstance(entity);
		if (!inst || !inst->HasCallback(ScriptCallback_OnLateUpdate) || !inst->luaInstance.valid())
			continue;

		sol::protected_function_result result = inst->OnLateUpdate(inst->luaInstance, dt);
		if (!result.valid())
		{
			sol::error err = result;
			LOG_ERROR("Lua OnLateUpdate error on entity {}: {}", static_cast<uint32_t>(entity), err.what());
			inst->OnLateUpdate = sol::nil;
			inst->callbackMask &= ~ScriptCallback_OnLateUpdate;
		}
	}
}

void ScriptSystem::OnStop()
{
	m_IsRunning = false;
	m_IsReady = false;

	auto scView = m_Scene.GetRegistry().view<ScriptComponent>();
	for (auto entity : scView)
	{
		if (m_Scene.IsChangingScene() && m_Scene.IsAutoloadEntity(entity))
			continue;

		OnEntityDestroyed(entity);
	}

	m_SignalBus.Clear();
	m_TaskScheduler.Clear();
	m_TweenManager.CancelAll();
}

void ScriptSystem::DispatchCollisionEvents()
{
	auto events = m_Scene.GetPhysicsSystem().FlushEvents();
	if (events.empty())
		return;

	auto dispatchEvent = [](ScriptInstance& inst, Physics::CollisionEventType type, Physics::CollisionInfo& info)
	{
		sol::protected_function* fn = nullptr;
		ScriptCallbackFlags flag = ScriptCallback_None;
		const char* name = "";

		if (info.isTrigger)
		{
			switch (type)
			{
			case Physics::CollisionEventType::ENTER: fn = &inst.OnTriggerEnter; flag = ScriptCallback_OnTriggerEnter; name = "OnTriggerEnter"; break;
			case Physics::CollisionEventType::STAY:  fn = &inst.OnTriggerStay;  flag = ScriptCallback_OnTriggerStay;  name = "OnTriggerStay";  break;
			case Physics::CollisionEventType::EXIT:  fn = &inst.OnTriggerExit;  flag = ScriptCallback_OnTriggerExit;  name = "OnTriggerExit";  break;
			}
		}
		else
		{
			switch (type)
			{
			case Physics::CollisionEventType::ENTER: fn = &inst.OnCollisionEnter; flag = ScriptCallback_OnCollisionEnter; name = "OnCollisionEnter"; break;
			case Physics::CollisionEventType::STAY:  fn = &inst.OnCollisionStay;  flag = ScriptCallback_OnCollisionStay;  name = "OnCollisionStay";  break;
			case Physics::CollisionEventType::EXIT:  fn = &inst.OnCollisionExit;  flag = ScriptCallback_OnCollisionExit;  name = "OnCollisionExit";  break;
			}
		}

		if (fn && inst.HasCallback(flag))
		{
			sol::protected_function_result result = (*fn)(inst.luaInstance, info);
			if (!result.valid())
			{
				sol::error err = result;
				LOG_ERROR("Lua {} error: {}", name, err.what());
			}
		}
	};

	for (auto& event : events)
	{
		const char* builtinSignal = "";
		ScriptCallbackFlags flag = ScriptCallback_None;
		if (event.isTrigger)
		{
			switch (event.eventType)
			{
			case Physics::CollisionEventType::ENTER: builtinSignal = "TriggerEnter"; flag = ScriptCallback_OnTriggerEnter; break;
			case Physics::CollisionEventType::STAY:  builtinSignal = "TriggerStay";  flag = ScriptCallback_OnTriggerStay;  break;
			case Physics::CollisionEventType::EXIT:  builtinSignal = "TriggerExit";  flag = ScriptCallback_OnTriggerExit;  break;
			}
		}
		else
		{
			switch (event.eventType)
			{
			case Physics::CollisionEventType::ENTER: builtinSignal = "CollisionEnter"; flag = ScriptCallback_OnCollisionEnter; break;
			case Physics::CollisionEventType::STAY:  builtinSignal = "CollisionStay";  flag = ScriptCallback_OnCollisionStay;  break;
			case Physics::CollisionEventType::EXIT:  builtinSignal = "CollisionExit";  flag = ScriptCallback_OnCollisionExit;  break;
			}
		}

		ScriptInstance* instA = FindInstance(event.entityA);
		if (m_Scene.IsEntityActive(event.entityA))
		{
			const bool hasCallbackA = instA && instA->luaInstance.valid() && instA->HasCallback(flag);
			const bool hasSignalA = m_SignalBus.HasListeners(event.entityA, builtinSignal);
			if (hasCallbackA || hasSignalA)
			{
				Physics::CollisionInfo info = BuildCollisionInfo(event.collision, event.entityB, event.isTrigger);
				if (hasCallbackA)
					dispatchEvent(*instA, event.eventType, info);
				if (hasSignalA)
					EmitBuiltinSignal(event.entityA, builtinSignal, { sol::make_object(m_ScriptEngine.GetState(), info) });
			}
		}

		ScriptInstance* instB = FindInstance(event.entityB);
		if (m_Scene.IsEntityActive(event.entityB))
		{
			const bool hasCallbackB = instB && instB->luaInstance.valid() && instB->HasCallback(flag);
			const bool hasSignalB = m_SignalBus.HasListeners(event.entityB, builtinSignal);
			if (hasCallbackB || hasSignalB)
			{
				Physics::CollisionInfo info = BuildCollisionInfo(event.collision, event.entityA, event.isTrigger);
				info.collision.normal *= -1.0f;
				if (hasCallbackB)
					dispatchEvent(*instB, event.eventType, info);
				if (hasSignalB)
					EmitBuiltinSignal(event.entityB, builtinSignal, { sol::make_object(m_ScriptEngine.GetState(), info) });
			}
		}
	}
}

Physics::CollisionInfo ScriptSystem::BuildCollisionInfo(const Physics::Collision& collision, entt::entity otherEntity, bool isTrigger)
{
	return { Entity(otherEntity, &m_Scene), collision, isTrigger };
}

void ScriptSystem::DispatchAnimationEvents()
{
	auto events = m_Scene.GetAnimationSystem().FlushEvents();
	if (events.empty())
		return;

	auto& reg = m_Scene.GetRegistry();

	for (const auto& ev : events)
	{
		if (!reg.valid(ev.entity))
			continue;

		Entity source(ev.entity, &m_Scene);

		for (auto& [entity, inst] : m_Instances)
		{
			if (!inst.luaInstance.valid() || !m_Scene.IsEntityActive(entity))
				continue;

			sol::protected_function_result result;

			switch (ev.type)
			{
			case Animation::EventType::Started:
				if (inst.HasCallback(ScriptCallback_OnAnimationStart))
					result = inst.OnAnimationStarted(inst.luaInstance, ev.clipName);
				break;

			case Animation::EventType::Looped:
				if (inst.HasCallback(ScriptCallback_OnAnimationLoop))
					result = inst.OnAnimationLooped(inst.luaInstance, ev.clipName);
				break;

			case Animation::EventType::Finished:
				if (inst.HasCallback(ScriptCallback_OnAnimationFinish))
					result = inst.OnAnimationFinished(inst.luaInstance, ev.clipName);
				break;

			case Animation::EventType::Triggered:
				if (inst.HasCallback(ScriptCallback_OnAnimationEvent))
					result = inst.OnAnimationEvent(inst.luaInstance, source, ev.eventName, ev.parameter);
				break;
			}

			if (result.valid() == false && result.status() != sol::call_status::ok)
			{
				sol::error err = result;
				LOG_ERROR("Lua Animation Event error: {}", err.what());
			}
		}

		if (m_Scene.IsEntityActive(ev.entity))
		{
			const char* builtinSignal = nullptr;
			switch (ev.type)
			{
			case Animation::EventType::Started:   builtinSignal = "AnimationStarted";  break;
			case Animation::EventType::Looped:    builtinSignal = "AnimationLooped";   break;
			case Animation::EventType::Finished:  builtinSignal = "AnimationFinished"; break;
			case Animation::EventType::Triggered: builtinSignal = "AnimationEvent";    break;
			}

			if (builtinSignal && m_SignalBus.HasListeners(ev.entity, builtinSignal))
			{
				sol::state& lua = m_ScriptEngine.GetState();
				if (ev.type == Animation::EventType::Triggered)
				{
					EmitBuiltinSignal(ev.entity, builtinSignal, {
						sol::make_object(lua, ev.eventName),
						sol::make_object(lua, ev.parameter)
					});
				}
				else
				{
					EmitBuiltinSignal(ev.entity, builtinSignal, {
						sol::make_object(lua, ev.clipName)
					});
				}
			}
		}
	}
}

void ScriptSystem::DispatchAudioEvents()
{
	auto events = m_Scene.GetAudioSystem().FlushEvents();
	if (events.empty())
		return;

	auto& reg = m_Scene.GetRegistry();

	for (const auto& ev : events)
	{
		if (!reg.valid(ev.entity) || !m_Scene.IsEntityActive(ev.entity))
			continue;

		if (ev.type != Audio::EventType::FINISHED)
			continue;

		ScriptInstance* inst = FindInstance(ev.entity);
		if (inst && inst->luaInstance.valid() && inst->HasCallback(ScriptCallback_OnAudioFinished))
		{
			sol::protected_function_result result = inst->OnAudioFinished(inst->luaInstance);
			if (!result.valid())
			{
				sol::error err = result;
				LOG_ERROR("Lua OnAudioFinished error: {}", err.what());
			}
		}

		if (m_SignalBus.HasListeners(ev.entity, "AudioFinished"))
			EmitBuiltinSignal(ev.entity, "AudioFinished", {});
	}
}
