#include "rvelapch.h"
#include "Asset/AssetRegistry.h"
#include "ScriptPropertyRegistry.h"
#include "Bindings/ScriptBindings.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/ScriptAsset.h"
#include "sol/sol.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <limits>
#include <unordered_set>

using namespace rv;

std::unordered_map<AssetUUID, std::vector<ScriptPropertyDef>> ScriptPropertyRegistry::s_PropertyCache;
std::unordered_map<AssetUUID, std::vector<std::string>> ScriptPropertyRegistry::s_SignalCache;
std::unordered_map<AssetUUID, std::vector<std::string>> ScriptPropertyRegistry::s_MethodCache;

static int SafeExtractorPanic(lua_State* L)
{
	const char* message = lua_tostring(L, -1);
	std::cerr << "[LUA PANIC] " << (message ? message : "unknown") << std::endl;
	return 0;
}

static sol::state& GetExtractorLuaState()
{
	static sol::state s_Lua;
	static bool s_Initialized = false;
	if (!s_Initialized)
	{
		s_Lua.set_panic(sol::c_call<decltype(&SafeExtractorPanic), &SafeExtractorPanic>);
		s_Lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::table, sol::lib::string);
		LuaBindings::RegisterMath(s_Lua);
		LuaBindings::RegisterCoreTypes(s_Lua);
		LuaBindings::RegisterInputAPI(s_Lua);
		s_Lua["AssetManager"] = s_Lua.create_table();
		s_Lua["Assets"] = s_Lua["AssetManager"];
		s_Initialized = true;
	}
	return s_Lua;
}

static void InferPropertyFromValue(ScriptPropertyDef& def, const sol::object& val)
{
	if (!val.valid())
		return;

	sol::type t = val.get_type();
	if (t == sol::type::boolean)
	{
		def.type = ScriptPropertyType::Bool;
		def.boolVal = val.as<bool>();
	}
	else if (t == sol::type::number)
	{
		lua_State* L = val.lua_state();
		val.push();
		if (lua_isinteger(L, -1))
		{
			def.type = ScriptPropertyType::Int;
			def.intVal = val.as<int>();
			def.floatVal = static_cast<float>(def.intVal);
		}
		else
		{
			def.type = ScriptPropertyType::Float;
			def.floatVal = val.as<float>();
			def.intVal = static_cast<int>(def.floatVal);
		}
		lua_pop(L, 1);
	}
	else if (t == sol::type::string)
	{
		std::string s = val.as<std::string>();
		if (s.length() == 36 && s[8] == '-' && s[13] == '-' && s[18] == '-' && s[23] == '-')
		{
			AssetUUID parsed = AssetUUID::FromString(s);
			if (parsed.IsValid())
			{
				def.type = ScriptPropertyType::AssetHandle;
				def.assetVal = parsed;
				return;
			}
		}
		def.type = ScriptPropertyType::String;
		def.stringVal = s;
	}
	else if (t == sol::type::userdata)
	{
		if (val.is<AssetHandle>())
		{
			def.type = ScriptPropertyType::AssetHandle;
			def.assetVal = val.as<AssetHandle>();
		}
		else if (val.is<AssetHandle*>())
		{
			AssetHandle* ptr = val.as<AssetHandle*>();
			if (ptr)
			{
				def.type = ScriptPropertyType::AssetHandle;
				def.assetVal = *ptr;
			}
		}
		else if (val.is<glm::vec2>())
		{
			def.type = ScriptPropertyType::Vec2;
			def.vec2Val = val.as<glm::vec2>();
		}
		else if (val.is<glm::vec2*>())
		{
			glm::vec2* ptr = val.as<glm::vec2*>();
			if (ptr)
			{
				def.type = ScriptPropertyType::Vec2;
				def.vec2Val = *ptr;
			}
		}
		else if (val.is<glm::vec3>())
		{
			def.type = ScriptPropertyType::Vec3;
			def.vec3Val = val.as<glm::vec3>();
		}
		else if (val.is<glm::vec3*>())
		{
			glm::vec3* ptr = val.as<glm::vec3*>();
			if (ptr)
			{
				def.type = ScriptPropertyType::Vec3;
				def.vec3Val = *ptr;
			}
		}
		else if (val.is<glm::vec4>())
		{
			def.type = ScriptPropertyType::Vec4;
			def.vec4Val = val.as<glm::vec4>();
		}
		else if (val.is<glm::vec4*>())
		{
			glm::vec4* ptr = val.as<glm::vec4*>();
			if (ptr)
			{
				def.type = ScriptPropertyType::Vec4;
				def.vec4Val = *ptr;
			}
		}
		else
		{
			sol::state_view sv(val.lua_state());
			sol::function toStr = sv["tostring"];
			if (toStr.valid())
			{
				std::string s = toStr(val);
				if (s.rfind("Vec2(", 0) == 0)
				{
					def.type = ScriptPropertyType::Vec2;
					float x = 0.0f, y = 0.0f;
					if (sscanf(s.c_str(), "Vec2(%f, %f)", &x, &y) >= 2)
						def.vec2Val = glm::vec2(x, y);
				}
				else if (s.rfind("Vec3(", 0) == 0)
				{
					def.type = ScriptPropertyType::Vec3;
					float x = 0.0f, y = 0.0f, z = 0.0f;
					if (sscanf(s.c_str(), "Vec3(%f, %f, %f)", &x, &y, &z) >= 3)
						def.vec3Val = glm::vec3(x, y, z);
				}
				else if (s.rfind("Vec4(", 0) == 0)
				{
					def.type = ScriptPropertyType::Vec4;
					float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
					if (sscanf(s.c_str(), "Vec4(%f, %f, %f, %f)", &x, &y, &z, &w) >= 4)
						def.vec4Val = glm::vec4(x, y, z, w);
				}
				else if (s.length() == 36 && s[8] == '-' && s[13] == '-' && s[18] == '-' && s[23] == '-')
				{
					def.type = ScriptPropertyType::AssetHandle;
					def.assetVal = AssetUUID::FromString(s);
				}
			}
		}
	}
}

static void ParsePropertyTableItem(ScriptPropertyDef& def, const sol::table& item)
{
	std::string typeStr;
	sol::object typeObj = item["type"];
	if (typeObj.valid() && typeObj.is<std::string>())
	{
		typeStr = typeObj.as<std::string>();
		std::transform(typeStr.begin(), typeStr.end(), typeStr.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	}

	sol::object minObj = item["min"];
	if (minObj.valid() && minObj.is<float>()) { def.minVal = minObj.as<float>(); def.hasRange = true; }

	sol::object maxObj = item["max"];
	if (maxObj.valid() && maxObj.is<float>()) { def.maxVal = maxObj.as<float>(); def.hasRange = true; }

	sol::object stepObj = item["step"];
	if (stepObj.valid() && stepObj.is<float>()) { def.step = stepObj.as<float>(); }

	sol::object defObj = item["default"];

	if (typeStr == "asset" || typeStr == "assethandle" || typeStr == "prefab" || typeStr == "material" || typeStr == "texture" || typeStr == "audio")
	{
		def.type = ScriptPropertyType::AssetHandle;
		if (defObj.valid())
		{
			if (defObj.is<std::string>())
			{
				std::string s = defObj.as<std::string>();
				if (s.length() == 36 && s[8] == '-' && s[13] == '-' && s[18] == '-' && s[23] == '-')
					def.assetVal = AssetUUID::FromString(s);
				else
					def.assetVal = AssetManager::Get().GetRegistry().GetUUID(s);
			}
			else if (defObj.is<AssetHandle>())
			{
				def.assetVal = defObj.as<AssetHandle>();
			}
			else if (defObj.is<AssetHandle*>())
			{
				AssetHandle* ptr = defObj.as<AssetHandle*>();
				if (ptr) def.assetVal = *ptr;
			}
		}
	}
	else if (typeStr == "float" || typeStr == "number")
	{
		def.type = ScriptPropertyType::Float;
		if (defObj.valid() && defObj.is<float>()) def.floatVal = defObj.as<float>();
	}
	else if (typeStr == "int" || typeStr == "integer")
	{
		def.type = ScriptPropertyType::Int;
		if (defObj.valid() && defObj.is<int>()) def.intVal = defObj.as<int>();
	}
	else if (typeStr == "bool" || typeStr == "boolean")
	{
		def.type = ScriptPropertyType::Bool;
		if (defObj.valid() && defObj.get_type() == sol::type::boolean) def.boolVal = defObj.as<bool>();
	}
	else if (typeStr == "string")
	{
		def.type = ScriptPropertyType::String;
		if (defObj.valid() && defObj.is<std::string>()) def.stringVal = defObj.as<std::string>();
	}
	else if (typeStr == "entity" || typeStr == "entityhandle")
	{
		def.type = ScriptPropertyType::Entity;
		if (defObj.valid())
		{
			try
			{
				if (defObj.is<std::string>())
				{
					const std::string str = defObj.as<std::string>();
					if (!str.empty())
						def.entityVal.uuid = std::stoull(str);
				}
				else if (defObj.is<uint64_t>())
					def.entityVal.uuid = defObj.as<uint64_t>();
				else if (defObj.is<int64_t>() && defObj.as<int64_t>() > 0)
					def.entityVal.uuid = static_cast<EntityUUID>(defObj.as<int64_t>());
			}
			catch (const std::exception&) {}
		}
	}
	else if (typeStr == "vec2")
	{
		def.type = ScriptPropertyType::Vec2;
		if (defObj.valid())
		{
			if (defObj.is<glm::vec2>()) def.vec2Val = defObj.as<glm::vec2>();
			else if (defObj.is<glm::vec2*>()) { auto* p = defObj.as<glm::vec2*>(); if (p) def.vec2Val = *p; }
			else if (defObj.is<sol::table>()) {
				sol::table t = defObj.as<sol::table>();
				if (t[1].valid() && t[2].valid()) def.vec2Val = glm::vec2(t[1].get<float>(), t[2].get<float>());
			}
			else {
				sol::state_view sv(defObj.lua_state());
				sol::function toStr = sv["tostring"];
				if (toStr.valid()) {
					std::string s = toStr(defObj);
					float x = 0, y = 0;
					if (sscanf(s.c_str(), "Vec2(%f, %f)", &x, &y) >= 2) def.vec2Val = glm::vec2(x, y);
				}
			}
		}
	}
	else if (typeStr == "vec3")
	{
		def.type = ScriptPropertyType::Vec3;
		if (defObj.valid())
		{
			if (defObj.is<glm::vec3>()) def.vec3Val = defObj.as<glm::vec3>();
			else if (defObj.is<glm::vec3*>()) { auto* p = defObj.as<glm::vec3*>(); if (p) def.vec3Val = *p; }
			else if (defObj.is<sol::table>()) {
				sol::table t = defObj.as<sol::table>();
				if (t[1].valid() && t[2].valid() && t[3].valid()) def.vec3Val = glm::vec3(t[1].get<float>(), t[2].get<float>(), t[3].get<float>());
			}
			else {
				sol::state_view sv(defObj.lua_state());
				sol::function toStr = sv["tostring"];
				if (toStr.valid()) {
					std::string s = toStr(defObj);
					float x = 0, y = 0, z = 0;
					if (sscanf(s.c_str(), "Vec3(%f, %f, %f)", &x, &y, &z) >= 3) def.vec3Val = glm::vec3(x, y, z);
				}
			}
		}
	}
	else if (typeStr == "vec4" || typeStr == "color")
	{
		def.type = (typeStr == "color") ? ScriptPropertyType::Color : ScriptPropertyType::Vec4;
		if (defObj.valid())
		{
			if (defObj.is<glm::vec4>()) def.vec4Val = defObj.as<glm::vec4>();
			else if (defObj.is<glm::vec4*>()) { auto* p = defObj.as<glm::vec4*>(); if (p) def.vec4Val = *p; }
			else if (defObj.is<sol::table>()) {
				sol::table t = defObj.as<sol::table>();
				if (t[1].valid() && t[2].valid() && t[3].valid() && t[4].valid())
					def.vec4Val = glm::vec4(t[1].get<float>(), t[2].get<float>(), t[3].get<float>(), t[4].get<float>());
			}
			else {
				sol::state_view sv(defObj.lua_state());
				sol::function toStr = sv["tostring"];
				if (toStr.valid()) {
					std::string s = toStr(defObj);
					float x = 0, y = 0, z = 0, w = 0;
					if (sscanf(s.c_str(), "Vec4(%f, %f, %f, %f)", &x, &y, &z, &w) >= 4) def.vec4Val = glm::vec4(x, y, z, w);
				}
			}
		}
	}
	else
	{
		if (defObj.valid())
			InferPropertyFromValue(def, defObj);
	}
}

namespace {

enum class LuaTokenType
{
	Identifier,
	String,
	Symbol,
	Other
};

struct LuaToken
{
	LuaTokenType type = LuaTokenType::Other;
	std::string text;
};

int MatchLuaLongBracket(const std::string& source, size_t pos)
{
	const size_t n = source.size();
	if (pos >= n || source[pos] != '[')
		return -1;

	size_t j = pos + 1;
	while (j < n && source[j] == '=')
		++j;

	if (j < n && source[j] == '[')
		return static_cast<int>(j - (pos + 1));

	return -1;
}

void ConsumeLuaLongBracket(const std::string& source, size_t& pos, int level, std::string* outText)
{
	const size_t n = source.size();
	pos += static_cast<size_t>(level) + 2;

	if (pos < n && source[pos] == '\r')
		++pos;
	if (pos < n && source[pos] == '\n')
		++pos;

	const size_t contentStart = pos;
	while (pos < n)
	{
		if (source[pos] == ']')
		{
			size_t j = pos + 1;
			int eqCount = 0;
			while (j < n && source[j] == '=' && eqCount < level)
			{
				++j;
				++eqCount;
			}
			if (eqCount == level && j < n && source[j] == ']')
			{
				if (outText)
					*outText = source.substr(contentStart, pos - contentStart);
				pos = j + 1;
				return;
			}
		}
		++pos;
	}

	if (outText)
		*outText = source.substr(contentStart);
}

std::vector<LuaToken> TokenizeLuaSource(const std::string& source)
{
	std::vector<LuaToken> tokens;
	const size_t n = source.size();
	size_t i = 0;

	while (i < n)
	{
		const unsigned char ch = static_cast<unsigned char>(source[i]);
		if (std::isspace(ch))
		{
			++i;
			continue;
		}

		if (source[i] == '-' && i + 1 < n && source[i + 1] == '-')
		{
			i += 2;
			const int level = MatchLuaLongBracket(source, i);
			if (level >= 0)
			{
				ConsumeLuaLongBracket(source, i, level, nullptr);
			}
			else
			{
				while (i < n && source[i] != '\n')
					++i;
			}
			continue;
		}

		const int longStrLevel = MatchLuaLongBracket(source, i);
		if (longStrLevel >= 0)
		{
			std::string text;
			ConsumeLuaLongBracket(source, i, longStrLevel, &text);
			tokens.push_back({ LuaTokenType::String, std::move(text) });
			continue;
		}

		if (source[i] == '"' || source[i] == '\'')
		{
			const char quote = source[i++];
			std::string text;
			while (i < n && source[i] != quote)
			{
				if (source[i] == '\\' && i + 1 < n)
				{
					const char esc = source[i + 1];
					switch (esc)
					{
					case 'n': text.push_back('\n'); break;
					case 'r': text.push_back('\r'); break;
					case 't': text.push_back('\t'); break;
					default:  text.push_back(esc); break;
					}
					i += 2;
				}
				else
				{
					text.push_back(source[i++]);
				}
			}
			if (i < n && source[i] == quote)
				++i;
			tokens.push_back({ LuaTokenType::String, std::move(text) });
			continue;
		}

		if (std::isalpha(ch) || source[i] == '_')
		{
			const size_t start = i++;
			while (i < n && (std::isalnum(static_cast<unsigned char>(source[i])) || source[i] == '_'))
				++i;
			tokens.push_back({ LuaTokenType::Identifier, source.substr(start, i - start) });
			continue;
		}

		if ((source[i] == '=' || source[i] == '~' || source[i] == '<' || source[i] == '>') && i + 1 < n && source[i + 1] == '=')
		{
			tokens.push_back({ LuaTokenType::Other, source.substr(i, 2) });
			i += 2;
			continue;
		}

		switch (source[i])
		{
		case '{':
		case '}':
		case '[':
		case ']':
		case '=':
		case ',':
		case ';':
		case '.':
		case '(':
		case ')':
			tokens.push_back({ LuaTokenType::Symbol, std::string(1, source[i]) });
			++i;
			break;
		default:
			tokens.push_back({ LuaTokenType::Other, std::string(1, source[i]) });
			++i;
			break;
		}
	}

	return tokens;
}

std::unordered_map<std::string, size_t> ExtractPropertySourceOrder(
	const std::string& scriptSource,
	const std::unordered_set<std::string>& validNames)
{
	std::unordered_map<std::string, size_t> orderMap;
	if (scriptSource.empty() || validNames.empty())
		return orderMap;

	const std::vector<LuaToken> tokens = TokenizeLuaSource(scriptSource);
	const size_t count = tokens.size();

	auto isSymbol = [&](size_t idx, const char* sym) -> bool {
		return idx < count && tokens[idx].type == LuaTokenType::Symbol && tokens[idx].text == sym;
	};

	std::vector<std::string> bestBlockKeys;
	size_t bestBlockScore = 0;
	std::vector<std::string> assignedKeys;

	for (size_t i = 0; i < count; ++i)
	{
		size_t openBraceIdx = std::string::npos;

		if (tokens[i].type == LuaTokenType::Identifier && tokens[i].text == "properties")
		{
			if (isSymbol(i + 1, "=") && isSymbol(i + 2, "{"))
			{
				openBraceIdx = i + 2;
			}
			else if (isSymbol(i + 1, ".") && i + 3 < count && tokens[i + 2].type == LuaTokenType::Identifier && isSymbol(i + 3, "="))
			{
				assignedKeys.push_back(tokens[i + 2].text);
			}
			else if (isSymbol(i + 1, "[") && i + 4 < count && tokens[i + 2].type == LuaTokenType::String && isSymbol(i + 3, "]") && isSymbol(i + 4, "="))
			{
				assignedKeys.push_back(tokens[i + 2].text);
			}
		}
		else if (isSymbol(i, "[") && i + 4 < count && tokens[i + 1].type == LuaTokenType::String && tokens[i + 1].text == "properties"
			&& isSymbol(i + 2, "]") && isSymbol(i + 3, "=") && isSymbol(i + 4, "{"))
		{
			openBraceIdx = i + 4;
		}

		if (openBraceIdx == std::string::npos)
			continue;

		std::vector<std::string> blockKeys;
		int braceDepth = 1;
		int parenDepth = 0;
		int bracketDepth = 0;
		bool atFieldStart = true;

		size_t k = openBraceIdx + 1;
		while (k < count && braceDepth > 0)
		{
			if (braceDepth == 1 && parenDepth == 0 && bracketDepth == 0 && atFieldStart)
			{
				if (tokens[k].type == LuaTokenType::Identifier && isSymbol(k + 1, "="))
				{
					blockKeys.push_back(tokens[k].text);
					atFieldStart = false;
					k += 2;
					continue;
				}
				if (isSymbol(k, "[") && k + 3 < count && tokens[k + 1].type == LuaTokenType::String && isSymbol(k + 2, "]") && isSymbol(k + 3, "="))
				{
					blockKeys.push_back(tokens[k + 1].text);
					atFieldStart = false;
					k += 4;
					continue;
				}
				atFieldStart = false;
			}

			if (isSymbol(k, "{"))
			{
				++braceDepth;
			}
			else if (isSymbol(k, "}"))
			{
				--braceDepth;
			}
			else if (isSymbol(k, "("))
			{
				++parenDepth;
			}
			else if (isSymbol(k, ")"))
			{
				if (parenDepth > 0)
					--parenDepth;
			}
			else if (isSymbol(k, "["))
			{
				++bracketDepth;
			}
			else if (isSymbol(k, "]"))
			{
				if (bracketDepth > 0)
					--bracketDepth;
			}
			else if ((isSymbol(k, ",") || isSymbol(k, ";")) && braceDepth == 1 && parenDepth == 0 && bracketDepth == 0)
			{
				atFieldStart = true;
			}

			++k;
		}

		size_t score = 0;
		for (const auto& key : blockKeys)
		{
			if (validNames.find(key) != validNames.end())
				++score;
		}

		if (score > 0 && score >= bestBlockScore)
		{
			bestBlockScore = score;
			bestBlockKeys = std::move(blockKeys);
		}
	}

	auto addKey = [&](const std::string& key) {
		if (validNames.find(key) != validNames.end() && orderMap.find(key) == orderMap.end())
		{
			const size_t nextIndex = orderMap.size();
			orderMap[key] = nextIndex;
		}
	};

	for (const auto& key : bestBlockKeys)
		addKey(key);

	for (const auto& key : assignedKeys)
		addKey(key);

	return orderMap;
}

} // namespace

std::vector<ScriptPropertyDef> ScriptPropertyRegistry::ExtractProperties(const std::string& scriptSource)
{
	std::vector<ScriptPropertyDef> properties;
	if (scriptSource.empty())
		return properties;

	sol::state& lua = GetExtractorLuaState();
	sol::environment env(lua, sol::create, lua.globals());

	sol::load_result loaded = lua.load(scriptSource);
	if (!loaded.valid())
		return properties;

	sol::protected_function func = loaded;
	env.set_on(func);
	sol::protected_function_result result = func();

	sol::table propsTable;
	if (result.valid() && result.get_type() == sol::type::table)
	{
		sol::table scriptTable = result;
		sol::optional<sol::table> p = scriptTable["properties"];
		if (p.has_value() && p.value().valid())
			propsTable = p.value();
	}

	if (!propsTable.valid())
	{
		sol::optional<sol::table> p = env["properties"];
		if (p.has_value() && p.value().valid())
			propsTable = p.value();
	}

	if (!propsTable.valid())
		return properties;

	std::vector<std::pair<double, ScriptPropertyDef>> arrayProperties;
	std::vector<ScriptPropertyDef> mapProperties;
	std::unordered_set<std::string> mapPropertyNames;

	for (const auto& [key, val] : propsTable)
	{
		ScriptPropertyDef def;
		if (key.get_type() == sol::type::number && val.get_type() == sol::type::table)
		{
			sol::table item = val.as<sol::table>();
			sol::object nameObj = item["name"];
			if (!nameObj.valid() || !nameObj.is<std::string>())
				continue;

			def.name = nameObj.as<std::string>();
			ParsePropertyTableItem(def, item);
			arrayProperties.emplace_back(key.as<double>(), std::move(def));
		}
		else if (key.is<std::string>())
		{
			def.name = key.as<std::string>();
			if (val.get_type() == sol::type::table)
			{
				sol::table item = val.as<sol::table>();
				ParsePropertyTableItem(def, item);
			}
			else
			{
				InferPropertyFromValue(def, val);
			}
			mapPropertyNames.insert(def.name);
			mapProperties.push_back(std::move(def));
		}
	}

	if (!arrayProperties.empty())
	{
		std::sort(arrayProperties.begin(), arrayProperties.end(), [](const auto& a, const auto& b) {
			return a.first < b.first;
		});
		properties.reserve(arrayProperties.size() + mapProperties.size());
		for (auto& [index, def] : arrayProperties)
			properties.push_back(std::move(def));
	}

	if (!mapProperties.empty())
	{
		const std::unordered_map<std::string, size_t> sourceOrder = ExtractPropertySourceOrder(scriptSource, mapPropertyNames);
		const size_t notFound = std::numeric_limits<size_t>::max();

		std::sort(mapProperties.begin(), mapProperties.end(), [&](const ScriptPropertyDef& a, const ScriptPropertyDef& b) {
			const auto itA = sourceOrder.find(a.name);
			const auto itB = sourceOrder.find(b.name);
			const size_t orderA = (itA != sourceOrder.end()) ? itA->second : notFound;
			const size_t orderB = (itB != sourceOrder.end()) ? itB->second : notFound;
			if (orderA != orderB)
				return orderA < orderB;
			return a.name < b.name;
		});

		properties.reserve(properties.size() + mapProperties.size());
		for (auto& def : mapProperties)
			properties.push_back(std::move(def));
	}

	return properties;
}

const std::vector<ScriptPropertyDef>& ScriptPropertyRegistry::GetScriptPropertyDefs(const AssetUUID& scriptUUID)
{
	auto it = s_PropertyCache.find(scriptUUID);
	if (it != s_PropertyCache.end())
		return it->second;

	auto scriptAsset = AssetManager::Get().GetAsset<ScriptAsset>(scriptUUID);
	if (scriptAsset && scriptAsset->IsValid())
		s_PropertyCache[scriptUUID] = ExtractProperties(scriptAsset->GetSource());
	else
		s_PropertyCache[scriptUUID] = {};

	return s_PropertyCache[scriptUUID];
}

void ScriptPropertyRegistry::InvalidateScriptPropertyDefs(const AssetUUID& scriptUUID)
{
	s_PropertyCache.erase(scriptUUID);
	s_SignalCache.erase(scriptUUID);
	s_MethodCache.erase(scriptUUID);
}

void ScriptPropertyRegistry::ClearScriptPropertyDefs()
{
	s_PropertyCache.clear();
	s_SignalCache.clear();
	s_MethodCache.clear();
}

static void ExtractSignalsAndMethods(const std::string& scriptSource, std::vector<std::string>& outSignals, std::vector<std::string>& outMethods)
{
	outSignals.clear();
	outMethods.clear();
	if (scriptSource.empty())
		return;

	sol::state& lua = GetExtractorLuaState();
	sol::environment env(lua, sol::create, lua.globals());

	sol::load_result loaded = lua.load(scriptSource);
	if (!loaded.valid())
		return;

	sol::protected_function func = loaded;
	env.set_on(func);
	sol::protected_function_result result = func();
	if (!result.valid() || result.get_type() != sol::type::table)
		return;

	sol::table scriptTable = result;

	sol::object signalsObject = scriptTable["signals"];
	if (signalsObject.valid() && signalsObject.get_type() == sol::type::table)
	{
		sol::table signalsTable = signalsObject.as<sol::table>();
		for (const auto& [key, value] : signalsTable)
		{
			if (value.get_type() == sol::type::string)
				outSignals.push_back(value.as<std::string>());
			else if (key.get_type() == sol::type::string && value.get_type() == sol::type::boolean && value.as<bool>())
				outSignals.push_back(key.as<std::string>());
		}
		std::sort(outSignals.begin(), outSignals.end());
		outSignals.erase(std::unique(outSignals.begin(), outSignals.end()), outSignals.end());
	}

	for (const auto& [key, value] : scriptTable)
	{
		if (key.get_type() == sol::type::string && value.get_type() == sol::type::function)
		{
			std::string name = key.as<std::string>();
			if (name.rfind("__", 0) != 0)
				outMethods.push_back(std::move(name));
		}
	}
	std::sort(outMethods.begin(), outMethods.end());
	outMethods.erase(std::unique(outMethods.begin(), outMethods.end()), outMethods.end());
}

const std::vector<std::string>& ScriptPropertyRegistry::GetScriptSignals(const AssetUUID& scriptUUID)
{
	auto it = s_SignalCache.find(scriptUUID);
	if (it != s_SignalCache.end())
		return it->second;

	std::vector<std::string> signals;
	std::vector<std::string> methods;
	auto scriptAsset = AssetManager::Get().GetAsset<ScriptAsset>(scriptUUID);
	if (scriptAsset && scriptAsset->IsValid())
		ExtractSignalsAndMethods(scriptAsset->GetSource(), signals, methods);

	s_SignalCache[scriptUUID] = std::move(signals);
	s_MethodCache[scriptUUID] = std::move(methods);
	return s_SignalCache[scriptUUID];
}

const std::vector<std::string>& ScriptPropertyRegistry::GetScriptMethods(const AssetUUID& scriptUUID)
{
	auto it = s_MethodCache.find(scriptUUID);
	if (it != s_MethodCache.end())
		return it->second;

	GetScriptSignals(scriptUUID);
	return s_MethodCache[scriptUUID];
}
