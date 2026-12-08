#pragma once
#include "sol/sol.hpp"
#include <cstdint>

namespace rv {

enum ScriptCallbackFlags : uint32_t
{
	ScriptCallback_None              = 0,
	ScriptCallback_OnCreate          = 1u << 0,
	ScriptCallback_OnReady           = 1u << 1,
	ScriptCallback_OnUpdate          = 1u << 2,
	ScriptCallback_OnFixedUpdate     = 1u << 3,
	ScriptCallback_OnLateUpdate      = 1u << 4,
	ScriptCallback_OnDestroy         = 1u << 5,
	ScriptCallback_OnEnabled         = 1u << 6,
	ScriptCallback_OnDisabled        = 1u << 7,
	ScriptCallback_OnScenePaused     = 1u << 8,
	ScriptCallback_OnSceneResumed    = 1u << 9,
	ScriptCallback_OnCollisionEnter  = 1u << 10,
	ScriptCallback_OnCollisionStay   = 1u << 11,
	ScriptCallback_OnCollisionExit   = 1u << 12,
	ScriptCallback_OnTriggerEnter    = 1u << 13,
	ScriptCallback_OnTriggerStay     = 1u << 14,
	ScriptCallback_OnTriggerExit     = 1u << 15,
	ScriptCallback_OnAnimationEvent  = 1u << 16,
	ScriptCallback_OnAnimationStart  = 1u << 17,
	ScriptCallback_OnAnimationFinish = 1u << 18,
	ScriptCallback_OnAnimationLoop   = 1u << 19,
	ScriptCallback_OnAudioFinished   = 1u << 20
};

struct ScriptInstance
{
	sol::table luaInstance;
	uint32_t callbackMask = ScriptCallback_None;

	sol::protected_function OnCreate;
	sol::protected_function OnReady;
	sol::protected_function OnUpdate;
	sol::protected_function OnFixedUpdate;
	sol::protected_function OnLateUpdate;
	sol::protected_function OnDestroy;
	sol::protected_function OnEnabled;
	sol::protected_function OnDisabled;
	sol::protected_function OnScenePaused;
	sol::protected_function OnSceneResumed;

	sol::protected_function OnCollisionEnter;
	sol::protected_function OnCollisionStay;
	sol::protected_function OnCollisionExit;
	sol::protected_function OnTriggerEnter;
	sol::protected_function OnTriggerStay;
	sol::protected_function OnTriggerExit;

	sol::protected_function OnAnimationEvent;
	sol::protected_function OnAnimationStarted;
	sol::protected_function OnAnimationFinished;
	sol::protected_function OnAnimationLooped;

	sol::protected_function OnAudioFinished;

	bool runtimeInitialized = false;
	bool runtimeReady = false;
	bool runtimeEnabled = false;
	bool runtimeScenePaused = false;
	bool runtimeDestroying = false;

	bool HasCallback(ScriptCallbackFlags flag) const noexcept
	{
		return (callbackMask & flag) != 0;
	}
};

}
