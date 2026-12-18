#include "rvelapch.h"
#include "sol/sol.hpp"
#include "AnimationBindings.h"
#include "Animation/LoopMode.h"
#include "Animation/EaseType.h"
#include "Script/ComponentHandle.h" 
#include "Scene/Components/AnimatorComponent.h"


using AnimatorHandle = rv::ComponentHandle<rv::AnimatorComponent>;

using namespace rv::Animation;

void rv::LuaBindings::RegisterAnimationAPI(sol::state& lua)
{
    lua.new_enum<LoopMode>("LoopMode", {
        { "None",     LoopMode::NONE     },
        { "Linear",   LoopMode::LINEAR   },
        { "PingPong", LoopMode::PINGPONG }
        });

    lua.new_enum<rv::Animation::EaseType>("EaseType", {
        { "Linear",    rv::Animation::EaseType::Linear      },
        { "EaseIn",    rv::Animation::EaseType::EaseIn     },
        { "EaseOut",   rv::Animation::EaseType::EaseOut    },
        { "EaseInOut", rv::Animation::EaseType::EaseInOut },
        { "EaseOutIn", rv::Animation::EaseType::EaseOutIn },
        { "Zero",      rv::Animation::EaseType::Zero        }
        });

    lua.new_usertype<AnimatorHandle>("AnimatorComponent",
        "IsValid", &AnimatorHandle::IsValid,

        // functions
        "Play", sol::overload(
            [](AnimatorHandle& h) {
                if (auto* c = h.Get()) c->Play();
            },
            [](AnimatorHandle& h, const std::string& clipName) {
                if (auto* c = h.Get()) c->Play(clipName, 0.0f);
            },
            [](AnimatorHandle& h, const std::string& clipName, float blendTime) {
                if (auto* c = h.Get()) c->Play(clipName, blendTime);
            }
        ),
        "Pause", [](AnimatorHandle& h) {
            if (auto* c = h.Get()) c->Pause();
        },
        "Stop", [](AnimatorHandle& h) {
            if (auto* c = h.Get()) c->Stop();
        },
        "SetClip", [](AnimatorHandle& h, const std::string& clipName) {
            if (auto* c = h.Get()) c->SetClip(clipName);
        },

        // properties
        "isPlaying", sol::property(
            [](AnimatorHandle& h) {
                return h.Get() ? h.Get()->isPlaying : false;
            },
            [](AnimatorHandle& h, bool playing) {
                if (auto* c = h.Get()) {
                    if (playing) c->Play();
                    else c->Pause();
                }
            }
        ),
        "currentTime", sol::property(
            [](AnimatorHandle& h) { return h.Get() ? h.Get()->currentTime : 0.0f; },
            [](AnimatorHandle& h, float time) { if (auto* c = h.Get()) c->currentTime = time; }
        ),
        "speed", sol::property(
            [](AnimatorHandle& h) { return h.Get() ? h.Get()->playbackSpeed : 1.0f; },
            [](AnimatorHandle& h, float spd) { if (auto* c = h.Get()) c->playbackSpeed = spd; }
        ),
        "currentClipName", sol::property(
            [](AnimatorHandle& h) { return h.Get() ? h.Get()->currentClipName : ""; }
        ),

        // read only
        "duration", sol::property([](AnimatorHandle& h) -> float {
            if (auto* c = h.Get()) {
                return c->currentClip ? c->currentClip->duration : 0.0f;
            }
            return 0.0f;
            }),
        "loopMode", sol::property(
            [](AnimatorHandle& h) -> LoopMode {
                if (auto* c = h.Get()) {
                    return c->currentClip ? c->currentClip->loopMode : LoopMode::NONE;
                }
                return LoopMode::NONE;
            },
            [](AnimatorHandle& h, LoopMode mode) {
                if (auto* c = h.Get()) {
                    if (c->currentClip) c->currentClip->loopMode = mode;
                }
            }
        ),
        "hasClip", [](AnimatorHandle& h, const std::string& clipName) -> bool {
            if (auto* c = h.Get()) {
                return c->library ? c->library->HasClip(clipName) : false;
            }
            return false;
        },

        // Animation Tree API
        "hasTree", sol::property([](AnimatorHandle& h) -> bool {
            return h.Get() ? h.Get()->HasTree() : false;
        }),
        "SetFloat", [](AnimatorHandle& h, const std::string& name, float value) {
            if (auto* c = h.Get()) c->SetFloat(name, value);
        },
        "GetFloat", [](AnimatorHandle& h, const std::string& name) -> float {
            return h.Get() ? h.Get()->GetFloat(name) : 0.0f;
        },
        "SetBool", [](AnimatorHandle& h, const std::string& name, bool value) {
            if (auto* c = h.Get()) c->SetBool(name, value);
        },
        "GetBool", [](AnimatorHandle& h, const std::string& name) -> bool {
            return h.Get() ? h.Get()->GetBool(name) : false;
        },
        "SetTrigger", [](AnimatorHandle& h, const std::string& name) {
            if (auto* c = h.Get()) c->SetTrigger(name);
        },
        "ResetTrigger", [](AnimatorHandle& h, const std::string& name) {
            if (auto* c = h.Get()) c->ResetTrigger(name);
        },
        "SetLayerWeight", sol::overload(
            [](AnimatorHandle& h, float weight) {
                if (auto* c = h.Get()) c->SetLayerWeight(weight, 1);
            },
            [](AnimatorHandle& h, float weight, int layerIndex) {
                if (auto* c = h.Get()) c->SetLayerWeight(weight, layerIndex);
            }
        ),
        "GetCurrentStateName", sol::overload(
            [](AnimatorHandle& h) -> std::string {
                return h.Get() ? h.Get()->GetCurrentStateName(0) : "";
            },
            [](AnimatorHandle& h, int layerIndex) -> std::string {
                return h.Get() ? h.Get()->GetCurrentStateName(layerIndex) : "";
            }
        ),
        "GetStateNormalizedTime", sol::overload(
            [](AnimatorHandle& h) -> float {
                return h.Get() ? h.Get()->GetStateNormalizedTime(0) : 0.0f;
            },
            [](AnimatorHandle& h, int layerIndex) -> float {
                return h.Get() ? h.Get()->GetStateNormalizedTime(layerIndex) : 0.0f;
            }
        ),
        "ForceState", sol::overload(
            [](AnimatorHandle& h, const std::string& stateName) {
                if (auto* c = h.Get()) c->ForceState(stateName, 0.0f, 0);
            },
            [](AnimatorHandle& h, const std::string& stateName, float blendTime) {
                if (auto* c = h.Get()) c->ForceState(stateName, blendTime, 0);
            },
            [](AnimatorHandle& h, const std::string& stateName, float blendTime, int layerIndex) {
                if (auto* c = h.Get()) c->ForceState(stateName, blendTime, layerIndex);
            }
        )
    );
}