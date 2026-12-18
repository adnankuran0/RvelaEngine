#pragma once
#include "json.hpp"
#include "Asset/AssetUUID.h"
#include "Asset/Types/AnimationLibraryAsset.h"
#include "Asset/Types/AnimationTreeAsset.h"
#include "Animation/AnimationClip.h"
#include "Animation/AnimationTreeRuntime.h"
#include <memory>
#include <string>
#include "Core/Ref.h"

namespace rv {

using json = nlohmann::json;

struct AnimatorComponent
{
    AssetUUID libraryUUID;
    AssetUUID treeUUID;
    std::shared_ptr<Animation::AnimationClip> currentClip = nullptr;
    std::string currentClipName = "";
    float playbackSpeed = 1.0f;
    bool autoplay = false;

    // Runtime playback state
    Ref<AnimationLibraryAsset> library;
    Ref<AnimationTreeAsset> treeAsset;
    Animation::AnimationTreeRuntime treeRuntime;
    float currentTime = 0.0f;
    float playbackDirection = 1.0f;
    bool isPlaying = false;
    bool isStarted = false;

    std::shared_ptr<Animation::AnimationClip> previousClip = nullptr;
    float previousTime = 0.0f;
    float previousPlaybackDirection = 1.0f;
    bool previousIsPlaying = false;
    bool isBlending = false;
    float blendDuration = 0.0f;
    float blendElapsed = 0.0f;

    AnimatorComponent() = default;
    AnimatorComponent(AssetUUID libUUID) { SetLibrary(libUUID); }

    void Play() { isPlaying = true; isStarted = false; }
    void Play(const std::string& clipName, float blendTime = 0.0f);
    void Pause() { isPlaying = false; }
    void Stop()
    {
        isPlaying = false;
        currentTime = 0.0f;
        playbackDirection = 1.0f;
        isBlending = false;
        previousClip = nullptr;
        previousTime = 0.0f;
        previousPlaybackDirection = 1.0f;
        previousIsPlaying = false;
        blendDuration = 0.0f;
        blendElapsed = 0.0f;
    }

    void SetLibrary(AssetUUID uuid);
    void SetTree(AssetUUID uuid);
    void SetClip(const std::string& clipName);

    bool HasTree() const { return treeAsset != nullptr; }

    void SetFloat(const std::string& name, float value) { treeRuntime.SetFloat(name, value); }
    float GetFloat(const std::string& name) const { return treeRuntime.GetFloat(name); }
    void SetBool(const std::string& name, bool value) { treeRuntime.SetBool(name, value); }
    bool GetBool(const std::string& name) const { return treeRuntime.GetBool(name); }
    void SetTrigger(const std::string& name) { treeRuntime.SetTrigger(name); }
    void ResetTrigger(const std::string& name) { treeRuntime.ResetTrigger(name); }
    void SetLayerWeight(float weight, int layerIndex = 1) { treeRuntime.SetLayerWeight(weight, layerIndex); }
    const std::string& GetCurrentStateName(int layerIndex = 0) const { return treeRuntime.GetCurrentStateName(layerIndex); }
    float GetStateNormalizedTime(int layerIndex = 0) const { return treeRuntime.GetStateNormalizedTime(layerIndex); }
    void ForceState(const std::string& stateName, float blendTime = 0.0f, int layerIndex = 0) { treeRuntime.ForceState(stateName, blendTime, layerIndex); }

    json Serialize() const;
    void Deserialize(const json& j);
};

}
