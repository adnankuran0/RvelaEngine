#pragma once
#include "miniaudio/miniaudio.h"
#include "Audio/AudioEffects.h"
#include "Audio/AudioEffectChain.h"
#include "Asset/Types/AudioClipAsset.h"
#include "Core/Ref.h"
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace rv {

struct AudioInstance;

enum class AttenuationModel
{
    None = 0,
    Inverse = 1,
    Linear = 2,
    Exponential = 3
};

enum class PlaybackState
{
    Stopped,
    Playing,
    Paused,
    Finished
};

struct AudioListenerData
{
    glm::vec3 position{ 0.0f };
    glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
    glm::vec3 up{ 0.0f, 1.0f, 0.0f };
    glm::vec3 velocity{ 0.0f };
};

struct AudioEmitterDesc
{
    Ref<AudioClipAsset> clip;
    float volume = 1.0f;
    float pitch = 1.0f;
    bool loop = false;
    bool spatial = true;

    AttenuationModel attenuationModel = AttenuationModel::Inverse;
    float minDistance = 1.0f;
    float maxDistance = 100.0f;
    float rolloff = 1.0f;

    bool doppler = true;
    float dopplerFactor = 1.0f;

    uint32_t busID = 0;
    std::vector<std::shared_ptr<AudioEffect>> effects;
};

struct EmitterEffectNode
{
    ma_node_base base;
    AudioInstance* instance = nullptr;
};

struct AudioInstance
{
    ma_sound sound{};
    ma_audio_buffer_ref bufferRef{};
    ma_decoder decoder{};
    bool usesDecoder = false;
    Ref<AudioClipAsset> clip;

    uint32_t busID = 0;
    PlaybackState state = PlaybackState::Stopped;

    EmitterEffectNode effectNode{};
    bool effectNodeInitialized = false;
    AudioEffectChain effectChain;

    void ProcessEffects(const float* in, float* out, uint32_t frameCount, uint32_t channels, uint32_t sampleRate)
    {
        effectChain.Process(in, out, frameCount, channels, sampleRate);
    }
};

} // namespace rv
