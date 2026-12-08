#pragma once
#include "entt/entt.h"
#include "sol/sol.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace rv {

class Scene;

class ScriptSignalBus
{
public:
	using InstanceResolver = std::function<sol::table(entt::entity)>;

	void RegisterEntitySignals(entt::entity entity, const sol::table& scriptTable);
	uint64_t Connect(Scene& scene, bool isRunning, entt::entity source, const std::string& signalName, entt::entity target, const std::string& methodName);
	bool Disconnect(entt::entity source, uint64_t connectionId);
	bool Emit(Scene& scene, bool isRunning, entt::entity source, const std::string& signalName, const std::vector<sol::object>& args, const InstanceResolver& resolveInstance);
	void DisconnectForEntity(entt::entity entity);
	void Clear();

private:
	struct SignalConnection
	{
		uint64_t id;
		entt::entity source;
		std::string signalName;
		entt::entity target;
		std::string methodName;
	};

	uint64_t m_NextConnectionId = 1;
	std::unordered_map<entt::entity, std::unordered_set<std::string>> m_SignalDefinitions;
	std::vector<SignalConnection> m_SignalConnections;
};

}
