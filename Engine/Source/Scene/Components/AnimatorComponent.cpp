#include "rvelapch.h"
#include "AnimatorComponent.h"
#include "Asset/AssetManager.h"

using namespace rv;

void AnimatorComponent::SetLibrary(AssetUUID uuid)
{
    libraryUUID = uuid;
    if (!uuid.IsValid())
    {
        library = nullptr;
        currentClip = nullptr;
        currentClipName = "";
        previousClip = nullptr;
        isBlending = false;
        return;
    }

    library = AssetManager::Get().GetAsset<AnimationLibraryAsset>(uuid);
    if (library && !library->GetClips().empty())
    {
        if (!currentClipName.empty() && library->HasClip(currentClipName))
        {
            SetClip(currentClipName);
        }
        else
        {
            SetClip(library->GetClips().begin()->first);
        }
    }
    else
    {
        currentClip = nullptr;
        currentClipName = "";
    }
}

void AnimatorComponent::SetTree(AssetUUID uuid)
{
    treeUUID = uuid;
    if (!uuid.IsValid())
    {
        treeAsset = nullptr;
        treeRuntime.Reset();
        return;
    }

    treeAsset = AssetManager::Get().GetAsset<AnimationTreeAsset>(uuid);
    if (treeAsset)
    {
        treeRuntime.InitFromTree(treeAsset->GetTree());
    }
    else
    {
        treeRuntime.Reset();
    }
}

void AnimatorComponent::SetClip(const std::string& clipName)
{
    if (!library) return;

    auto clip = library->GetClip(clipName);
    if (clip)
    {
        currentClip = clip;
        currentClipName = clipName;
        currentTime = 0.0f;
        playbackDirection = 1.0f;
    }

    isStarted = false;
}

void AnimatorComponent::Play(const std::string& clipName, float blendTime)
{
    if (!library || !library->HasClip(clipName))
        return;

    if (currentClipName == clipName && isPlaying)
        return;

    bool wantsBlend = blendTime > 0.0f && currentClip != nullptr;

    if (wantsBlend)
    {
        previousClip = currentClip;
        previousTime = currentTime;
        previousPlaybackDirection = playbackDirection;
        previousIsPlaying = isPlaying;
        isBlending = true;
        blendDuration = blendTime;
        blendElapsed = 0.0f;
    }
    else
    {
        previousClip = nullptr;
        previousTime = 0.0f;
        previousPlaybackDirection = 1.0f;
        previousIsPlaying = false;
        isBlending = false;
        blendDuration = 0.0f;
        blendElapsed = 0.0f;
    }

    SetClip(clipName);
    isPlaying = true;
    isStarted = false;
}

json AnimatorComponent::Serialize() const
{
    json j;
    j["libraryUUID"] = libraryUUID.ToString();
    if (treeUUID.IsValid())
        j["treeUUID"] = treeUUID.ToString();
    j["currentClipName"] = currentClipName;
    j["playbackSpeed"] = playbackSpeed;
    j["autoplay"] = autoplay;
    return j;
}

void AnimatorComponent::Deserialize(const json& j)
{
    if (j.contains("libraryUUID"))
    {
        std::string uuidStr = j["libraryUUID"];
        SetLibrary(AssetUUID::FromString(uuidStr));
    }
    if (j.contains("treeUUID"))
    {
        std::string uuidStr = j["treeUUID"];
        SetTree(AssetUUID::FromString(uuidStr));
    }
    if (j.contains("currentClipName"))
    {
        std::string clipName = j["currentClipName"];
        SetClip(clipName);
    }
    if (j.contains("autoplay"))
    {
        autoplay = j["autoplay"];
    }
    playbackSpeed = j.value("playbackSpeed", 1.0f);
}