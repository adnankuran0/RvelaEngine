#pragma once
#include "entt/entt.h"
#include "sol/sol.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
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
	bool EmitBuiltin(Scene& scene, bool isRunning, entt::entity source, const std::string& signalName, const std::vector<sol::object>& args, const InstanceResolver& resolveInstance);
	bool HasListeners(entt::entity source, std::string_view signalName) const;
	void DisconnectForEntity(entt::entity entity);
	void Clear();

	static std::vector<std::string> GetBuiltinSignalsForEntity(const Scene& scene, entt::entity entity);
	static bool HasBuiltinSignal(const Scene& scene, entt::entity entity, std::string_view signalName);

private:
	struct TransparentStringHash
	{
		using is_transparent = void;
		size_t operator()(std::string_view sv) const noexcept { return std::hash<std::string_view>{}(sv); }
	};

	struct SignalConnection
	{
		uint64_t id;
		entt::entity source;
		std::string signalName;
		entt::entity target;
		std::string methodName;
	};

	bool DispatchToListeners(Scene& scene, entt::entity source, const std::string& signalName, const std::vector<sol::object>& args, const InstanceResolver& resolveInstance);

	uint64_t m_NextConnectionId = 1;
	std::unordered_map<entt::entity, std::unordered_set<std::string>> m_SignalDefinitions;
	std::unordered_map<entt::entity, std::unordered_map<std::string, std::vector<SignalConnection>, TransparentStringHash, std::equal_to<>>> m_ConnectionsBySource;
};

}
