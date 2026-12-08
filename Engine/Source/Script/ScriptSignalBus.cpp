#include "rvelapch.h"
#include "ScriptSignalBus.h"
#include "Scene/Scene.h"
#include "Scene/Components/ScriptComponent.h"
#include <algorithm>

using namespace rv;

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

uint64_t ScriptSignalBus::Connect(Scene& scene, bool isRunning, entt::entity source, const std::string& signalName, entt::entity target, const std::string& methodName)
{
	if (!isRunning || signalName.empty() || methodName.empty() ||
		!scene.GetRegistry().valid(source) || !scene.GetRegistry().valid(target) ||
		!scene.GetRegistry().any_of<ScriptComponent>(source) || !scene.GetRegistry().any_of<ScriptComponent>(target))
		return 0;

	for (const auto& connection : m_SignalConnections)
	{
		if (connection.source == source && connection.signalName == signalName &&
			connection.target == target && connection.methodName == methodName)
			return connection.id;
	}

	const uint64_t id = m_NextConnectionId++;
	m_SignalConnections.push_back({ id, source, signalName, target, methodName });
	return id;
}

bool ScriptSignalBus::Disconnect(entt::entity source, uint64_t connectionId)
{
	auto it = std::find_if(m_SignalConnections.begin(), m_SignalConnections.end(),
		[source, connectionId](const SignalConnection& connection)
		{
			return connection.id == connectionId && connection.source == source;
		});
	if (it == m_SignalConnections.end())
		return false;

	m_SignalConnections.erase(it);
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

	std::vector<SignalConnection> listeners;
	for (const auto& connection : m_SignalConnections)
	{
		if (connection.source == source && connection.signalName == signalName)
			listeners.push_back(connection);
	}

	for (const auto& listener : listeners)
	{
		const bool stillConnected = std::any_of(m_SignalConnections.begin(), m_SignalConnections.end(),
			[&listener](const SignalConnection& connection) { return connection.id == listener.id; });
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

void ScriptSignalBus::DisconnectForEntity(entt::entity entity)
{
	m_SignalDefinitions.erase(entity);
	std::erase_if(m_SignalConnections, [entity](const SignalConnection& connection)
	{
		return connection.source == entity || connection.target == entity;
	});
}

void ScriptSignalBus::Clear()
{
	m_SignalDefinitions.clear();
	m_SignalConnections.clear();
}
