#pragma once
#include "ScriptProperty.h"
#include "Asset/AssetUUID.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace rv {

class ScriptPropertyRegistry
{
public:
	static std::vector<ScriptPropertyDef> ExtractProperties(const std::string& scriptSource);
	static const std::vector<ScriptPropertyDef>& GetScriptPropertyDefs(const AssetUUID& scriptUUID);
	static const std::vector<std::string>& GetScriptSignals(const AssetUUID& scriptUUID);
	static const std::vector<std::string>& GetScriptMethods(const AssetUUID& scriptUUID);
	static void InvalidateScriptPropertyDefs(const AssetUUID& scriptUUID);
	static void ClearScriptPropertyDefs();

private:
	static std::unordered_map<AssetUUID, std::vector<ScriptPropertyDef>> s_PropertyCache;
	static std::unordered_map<AssetUUID, std::vector<std::string>> s_SignalCache;
	static std::unordered_map<AssetUUID, std::vector<std::string>> s_MethodCache;
};

}
