#pragma once
#include "json.hpp"
#include "Asset/AssetUUID.h"
#include "Scene/EntityUUID.h"
#include <string>
#include <vector>

namespace rv {

using json = nlohmann::json;

struct ScriptSignalConnection
{
	EntityUUID sourceEntityUUID = 0;
	std::string signalName;
	std::string methodName;
};

struct ScriptComponent
{
	AssetUUID scriptAssetUUID = AssetUUID::Invalid();
	json propertyValues = json::object();
	std::vector<ScriptSignalConnection> signalConnections;

	json Serialize() const;
	void Deserialize(const json& j);
};

}
