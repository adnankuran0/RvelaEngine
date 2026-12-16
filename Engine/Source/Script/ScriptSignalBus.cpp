#include "rvelapch.h"
#include "ScriptSignalBus.h"
#include "Scene/Scene.h"
#include "Scene/Components/ScriptComponent.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Scene/Components/AnimatorComponent.h"
#include "Scene/Components/AudioEmitterComponent.h"
#include "Scene/Components/UIComponents.h"
#include <algorithm>
#include <array>

using namespace rv;

namespace
{
	constexpr std::array<const char*, 6> kPhysicsBuiltinSignals = {
		"CollisionEnter", "CollisionStay", "CollisionExit",
		"TriggerEnter", "TriggerStay", "TriggerExit"
	};

	constexpr std::array<const char*, 4> kAnimatorBuiltinSignals = {
		"AnimationStarted", "AnimationFinished", "AnimationLooped", "AnimationEvent"
	};

	constexpr std::array<const char*, 1> kAudioBuiltinSignals = {
		"AudioFinished"
	};

	constexpr std::array<const char*, 3> kLifecycleBuiltinSignals = {
		"Enabled", "Disabled", "Destroying"
	};

	constexpr std::array<const char*, 5> kUIButtonBuiltinSignals = {
		"Clicked", "HoverEnter", "HoverExit", "Pressed", "Released"
	};

	constexpr std::array<const char*, 1> kUISliderBuiltinSignals = {
		"ValueChanged"
	};

	constexpr std::array<const char*, 1> kUICheckboxBuiltinSignals = {
		"Toggled"
	};

	constexpr std::array<const char*, 2> kUITextInputBuiltinSignals = {
		"TextChanged", "Submitted"
	};

	constexpr std::array<const char*, 1> kUIScrollRectBuiltinSignals = {
		"ScrollChanged"
	};

	constexpr std::array<const char*, 1> kUITabContainerBuiltinSignals = {
		"TabChanged"
	};

	bool HasPhysicsComponent(const entt::registry& reg, entt::entity entity)
	{
		return reg.any_of<
			RigidbodyComponent,
			BoxColliderComponent,
			SphereColliderComponent,
			CapsuleColliderComponent,
			CylinderColliderComponent,
			MeshColliderComponent,
			ConvexHullColliderComponent,
			TerrainColliderComponent>(entity);
	}
}

std::vector<std::string> ScriptSignalBus::GetBuiltinSignalsForEntity(const Scene& scene, entt::entity entity)
{
	std::vector<std::string> signals;
	const auto& reg = scene.GetRegistry();
	if (entity == entt::null || !reg.valid(entity))
		return signals;

	if (HasPhysicsComponent(reg, entity))
	{
		for (const char* name : kPhysicsBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<AnimatorComponent>(entity))
	{
		for (const char* name : kAnimatorBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<AudioEmitterComponent>(entity))
	{
		for (const char* name : kAudioBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<UIButtonComponent>(entity))
	{
		for (const char* name : kUIButtonBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<UISliderComponent>(entity))
	{
		for (const char* name : kUISliderBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<UICheckboxComponent>(entity))
	{
		for (const char* name : kUICheckboxBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<UITextInputComponent>(entity))
	{
		for (const char* name : kUITextInputBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<UIScrollRectComponent>(entity))
	{
		for (const char* name : kUIScrollRectBuiltinSignals)
			signals.emplace_back(name);
	}

	if (reg.any_of<UITabContainerComponent>(entity))
	{
		for (const char* name : kUITabContainerBuiltinSignals)
			signals.emplace_back(name);
	}

	for (const char* name : kLifecycleBuiltinSignals)
		signals.emplace_back(name);

	return signals;
}

bool ScriptSignalBus::HasBuiltinSignal(const Scene& scene, entt::entity entity, std::string_view signalName)
{
	const auto& reg = scene.GetRegistry();
	if (entity == entt::null || !reg.valid(entity))
		return false;

	for (const char* name : kLifecycleBuiltinSignals)
	{
		if (signalName == name)
			return true;
	}

	if (HasPhysicsComponent(reg, entity))
	{
		for (const char* name : kPhysicsBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<AnimatorComponent>(entity))
	{
		for (const char* name : kAnimatorBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<AudioEmitterComponent>(entity))
	{
		for (const char* name : kAudioBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<UIButtonComponent>(entity))
	{
		for (const char* name : kUIButtonBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<UISliderComponent>(entity))
	{
		for (const char* name : kUISliderBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<UICheckboxComponent>(entity))
	{
		for (const char* name : kUICheckboxBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<UITextInputComponent>(entity))
	{
		for (const char* name : kUITextInputBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<UIScrollRectComponent>(entity))
	{
		for (const char* name : kUIScrollRectBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	if (reg.any_of<UITabContainerComponent>(entity))
	{
		for (const char* name : kUITabContainerBuiltinSignals)
		{
			if (signalName == name)
				return true;
		}
	}

	return false;
}

void ScriptSignalBus::RegisterEntitySignals(entt::entity entity, const sol::table& scriptTable)
{
	m_SignalDefinitions.erase(entity);
	if (!scriptTable.valid())
		return;

	sol::object signalsObject = scriptTable["signals"];
	if (!signalsObject.valid() || signalsObject.get_type() != sol::type::table)
		return;

	sol::table signals = signalsObject.as<sol::table>();
	for (const auto& [key, value] : signals)
	{
		if (value.get_type() == sol::type::string)
			m_SignalDefinitions[entity].insert(value.as<std::string>());
		else if (key.get_type() == sol::type::string && value.get_type() == sol::type::boolean && value.as<bool>())
			m_SignalDefinitions[entity].insert(key.as<std::string>());
	}
}

bool ScriptSignalBus::HasListeners(entt::entity source, std::string_view signalName) const
{
	if (m_ConnectionsBySource.empty())
		return false;

	auto srcIt = m_ConnectionsBySource.find(source);
	if (srcIt == m_ConnectionsBySource.end())
		return false;

	auto sigIt = srcIt->second.find(signalName);
	return sigIt != srcIt->second.end() && !sigIt->second.empty();
}

uint64_t ScriptSignalBus::Connect(Scene& scene, bool isRunning, entt::entity source, const std::string& signalName, entt::entity target, const std::string& methodName)
{
	const auto& reg = scene.GetRegistry();
	if (!isRunning || signalName.empty() || methodName.empty() ||
		!reg.valid(source) || !reg.valid(target) ||
		!reg.any_of<ScriptComponent>(target))
		return 0;

	if (!reg.any_of<ScriptComponent>(source) && !HasBuiltinSignal(scene, source, signalName))
		return 0;

	auto& bucket = m_ConnectionsBySource[source][signalName];
	for (const auto& connection : bucket)
	{
		if (connection.target == target && connection.methodName == methodName)
			return connection.id;
	}

	const uint64_t id = m_NextConnectionId++;
	bucket.push_back({ id, source, signalName, target, methodName });
	return id;
}

bool ScriptSignalBus::Disconnect(entt::entity source, uint64_t connectionId)
{
	auto srcIt = m_ConnectionsBySource.find(source);
	if (srcIt == m_ConnectionsBySource.end())
		return false;

	for (auto sigIt = srcIt->second.begin(); sigIt != srcIt->second.end(); ++sigIt)
	{
		auto& bucket = sigIt->second;
		auto it = std::find_if(bucket.begin(), bucket.end(),
			[connectionId](const SignalConnection& connection)
			{
				return connection.id == connectionId;
			});
		if (it != bucket.end())
		{
			bucket.erase(it);
			if (bucket.empty())
				srcIt->second.erase(sigIt);
			if (srcIt->second.empty())
				m_ConnectionsBySource.erase(srcIt);
			return true;
		}
	}

	return false;
}

bool ScriptSignalBus::DispatchToListeners(Scene& scene, entt::entity source, const std::string& signalName, const std::vector<sol::object>& args, const InstanceResolver& resolveInstance)
{
	auto srcIt = m_ConnectionsBySource.find(source);
	if (srcIt == m_ConnectionsBySource.end())
		return true;

	auto sigIt = srcIt->second.find(signalName);
	if (sigIt == srcIt->second.end() || sigIt->second.empty())
		return true;

	std::vector<SignalConnection> listeners = sigIt->second;

	for (const auto& listener : listeners)
	{
		bool stillConnected = false;
		auto curSrc = m_ConnectionsBySource.find(source);
		if (curSrc != m_ConnectionsBySource.end())
		{
			auto curSig = curSrc->second.find(signalName);
			if (curSig != curSrc->second.end())
			{
				stillConnected = std::any_of(curSig->second.begin(), curSig->second.end(),
					[&listener](const SignalConnection& connection) { return connection.id == listener.id; });
			}
		}
		if (!stillConnected || !scene.GetRegistry().valid(listener.target))
			continue;

		sol::table targetInstance = resolveInstance(listener.target);
		if (!targetInstance.valid())
			continue;

		sol::object methodObject = targetInstance[listener.methodName];
		if (!methodObject.valid() || methodObject.get_type() != sol::type::function)
		{
			LOG_WARN("Lua signal receiver method '{}' was not found on entity {}", listener.methodName, static_cast<uint32_t>(listener.target));
			continue;
		}

		sol::protected_function method = methodObject;
		sol::protected_function_result result = method(targetInstance, sol::as_args(args));
		if (!result.valid())
		{
			sol::error err = result;
			LOG_ERROR("Lua signal '{}' callback '{}' error: {}", signalName, listener.methodName, err.what());
		}
	}

	return true;
}

bool ScriptSignalBus::Emit(Scene& scene, bool isRunning, entt::entity source, const std::string& signalName, const std::vector<sol::object>& args, const InstanceResolver& resolveInstance)
{
	if (!isRunning || !scene.GetRegistry().valid(source))
		return false;

	auto definitions = m_SignalDefinitions.find(source);
	if (definitions == m_SignalDefinitions.end() || !definitions->second.contains(signalName))
	{
		LOG_WARN("Cannot emit undefined Lua signal '{}' from entity {}", signalName, static_cast<uint32_t>(source));
		return false;
	}

	return DispatchToListeners(scene, source, signalName, args, resolveInstance);
}

bool ScriptSignalBus::EmitBuiltin(Scene& scene, bool isRunning, entt::entity source, const std::string& signalName, const std::vector<sol::object>& args, const InstanceResolver& resolveInstance)
{
	if (!isRunning || !scene.GetRegistry().valid(source) || !HasListeners(source, signalName))
		return false;

	return DispatchToListeners(scene, source, signalName, args, resolveInstance);
}

void ScriptSignalBus::DisconnectForEntity(entt::entity entity)
{
	m_SignalDefinitions.erase(entity);
	m_ConnectionsBySource.erase(entity);

	for (auto srcIt = m_ConnectionsBySource.begin(); srcIt != m_ConnectionsBySource.end();)
	{
		for (auto sigIt = srcIt->second.begin(); sigIt != srcIt->second.end();)
		{
			std::erase_if(sigIt->second, [entity](const SignalConnection& connection)
			{
				return connection.target == entity;
			});
			if (sigIt->second.empty())
				sigIt = srcIt->second.erase(sigIt);
			else
				++sigIt;
		}

		if (srcIt->second.empty())
			srcIt = m_ConnectionsBySource.erase(srcIt);
		else
			++srcIt;
	}
}

void ScriptSignalBus::Clear()
{
	m_SignalDefinitions.clear();
	m_ConnectionsBySource.clear();
}
