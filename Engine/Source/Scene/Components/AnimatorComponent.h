#pragma once
#include "json.hpp"
#include "Asset/AssetUUID.h"
#include "Asset/Types/AnimationLibraryAsset.h"
#include "Animation/AnimationClip.h"
#include <memory>
#include <string>
#include "Core/Ref.h"

namespace rv {

using json = nlohmann::json;

struct AnimatorComponent
{
    AssetUUID libraryUUID;
    std::shared_ptr<Animation::AnimationClip> currentClip = nullptr;
    std::string currentClipName = "";
    float playbackSpeed = 1.0f;
    bool autoplay = false;

    // Runtime playback state
    Ref<AnimationLibraryAsset> library;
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
    void SetClip(const std::string& clipName);

    json Serialize() const;
    void Deserialize(const json& j);
};

}
