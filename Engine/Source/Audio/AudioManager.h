#pragma once
#include "miniaudio/miniaudio.h"
#include "Audio/AudioInstance.h"
#include "Audio/AudioBus.h"
#include "Audio/AudioEffects.h"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace rv {

class AudioManager
{
public:
    AudioManager();
    ~AudioManager();

    inline static void Init() { Get(); }
    static AudioManager& Get()
    {
        static AudioManager instance;
        return instance;
    }

    ma_engine* GetEngine() { return &m_Engine; }

    uint32_t CreateInstance(const AudioEmitterDesc& desc);
    void DestroyInstance(uint32_t instanceID);
    void StopAllInstances();

    void Play(uint32_t instanceID);
    void Stop(uint32_t instanceID);
    void Pause(uint32_t instanceID);
    void Resume(uint32_t instanceID);

    bool IsPlaying(uint32_t instanceID) const;
    bool IsPaused(uint32_t instanceID) const;

    void Seek(uint32_t instanceID, float seconds);
    float GetPlaybackPosition(uint32_t instanceID) const;

    void SetVolume(uint32_t instanceID, float volume);
    void SetPitch(uint32_t instanceID, float pitch);
    void SetLoop(uint32_t instanceID, bool loop);
    void SetSpatial(uint32_t instanceID, bool spatial);

    void SetPosition(uint32_t instanceID, const glm::vec3& pos);
    void SetVelocity(uint32_t instanceID, const glm::vec3& vel);

    void SetAttenuationModel(uint32_t instanceID, AttenuationModel model);
    void SetMinDistance(uint32_t instanceID, float minDist);
    void SetMaxDistance(uint32_t instanceID, float maxDist);
    void SetRolloff(uint32_t instanceID, float rolloff);
    void SetDopplerFactor(uint32_t instanceID, float factor);

    void SetListenerPosition(const glm::vec3& pos);
    const glm::vec3& GetListenerPosition() const { return m_ListenerPosition; }
    void SetListenerDirection(const glm::vec3& forward, const glm::vec3& up);
    void SetListenerVelocity(const glm::vec3& vel);
    void UpdateListener(const AudioListenerData& listener);

    AudioBus* CreateBus();
    bool DestroyBus(uint32_t busID);
    AudioBus* GetBus(uint32_t id);
    int GetBusID(const std::string& name);
    void SetBusVolume(uint32_t busID, float volume);
    float GetBusVolume(uint32_t busID);
    bool SetParentBus(uint32_t busID, uint32_t parentBusID);
    void SetBus(uint32_t instanceID, uint32_t busID);
    std::vector<std::unique_ptr<AudioBus>>& GetBusses() { return m_Busses; }

    void AddBusEffect(uint32_t busID, std::shared_ptr<AudioEffect> effect);
    void RemoveBusEffect(uint32_t busID, size_t index);

    void AddEmitterEffect(uint32_t instanceID, std::shared_ptr<AudioEffect> effect);
    void RemoveEmitterEffect(uint32_t instanceID, size_t index);
    void ClearEmitterEffects(uint32_t instanceID);

    json SaveBusLayout();
    void LoadBusLayout(const std::string& jsonStr);

    PlaybackState GetPlaybackState(uint32_t instanceID) const;
    void SyncState(uint32_t instanceID);

private:
    AudioInstance* GetInstance(uint32_t instanceID);
    const AudioInstance* GetInstance(uint32_t instanceID) const;
    static ma_attenuation_model ToMA(AttenuationModel model);
    void CreateMasterBus();
    void UninitInstance(AudioInstance& inst);

private:
    ma_engine m_Engine;

    uint32_t m_NextInstanceID = 0;
    std::unordered_map<uint32_t, AudioInstance> m_Instances;

    std::vector<std::unique_ptr<AudioBus>> m_Busses;
    AudioBus* m_MasterBus = nullptr;
    uint32_t m_NextBusID = 1; // 0 is assigned to master bus
    glm::vec3 m_ListenerPosition{ 0.0f };
};

} // namespace rv
