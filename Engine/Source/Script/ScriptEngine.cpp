#include "rvelapch.h"
#include "ScriptEngine.h"
#include "Bindings/ScriptBindings.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "sol/variadic_args.hpp"

using namespace rv;

static int SafeLuaPanic(lua_State* L)
{
	const char* message = lua_tostring(L, -1);
	std::cerr << "[LUA PANIC] " << (message ? message : "unknown") << std::endl;
	return 0;
}

void ScriptEngine::Init()
{
	m_State.set_panic(sol::c_call<decltype(&SafeLuaPanic), &SafeLuaPanic>);
	m_State.open_libraries(sol::lib::base, sol::lib::math, sol::lib::table, sol::lib::string, sol::lib::os, sol::lib::coroutine, sol::lib::io);

	m_State.script("function await(seconds) return coroutine.yield(math.max(0, seconds or 0)) end");

	InitOverrides();

	LuaBindings::RegisterMath(m_State);
	LuaBindings::RegisterCoreTypes(m_State);
	LuaBindings::RegisterDebugAPI(m_State);
	LuaBindings::RegisterComponents(m_State);
	LuaBindings::RegisterInputAPI(m_State);
	Engine* engine = Engine::Get();
	LuaBindings::RegisterSceneAPI(m_State, engine ? &engine->GetSceneManager() : nullptr);
	LuaBindings::RegisterPhysicsAPI(m_State);
	LuaBindings::RegisterAudioAPI(m_State);
	LuaBindings::RegisterAnimationAPI(m_State);
	LuaBindings::RegisterUIComponents(m_State);
	LuaBindings::RegisterTweenAPI(m_State);
	LuaBindings::RegisterNavigationAPI(m_State);
}

void ScriptEngine::InitOverrides()
{
	m_State["print"] = [](sol::variadic_args va) {
		std::stringstream ss;
		bool first = true;

		for (auto v : va)
		{
			if (!first)
				ss << "\t";

			sol::state_view lua_state = va.lua_state();
			std::string str = lua_state["tostring"](v);
			ss << str;
			first = false;
		}

		std::string output = ss.str();
		std::cout << "[LUA] " << output << std::endl;
		RvelaLog::LogLua(output);
	};
}
