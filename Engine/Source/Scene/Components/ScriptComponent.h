#pragma once
#include "json.hpp"
#include "Asset/AssetUUID.h"

namespace rv {

using json = nlohmann::json;

struct ScriptComponent
{
	AssetUUID scriptAssetUUID = AssetUUID::Invalid();
	json propertyValues = json::object();

	json Serialize() const;
	void Deserialize(const json& j);
};

}
