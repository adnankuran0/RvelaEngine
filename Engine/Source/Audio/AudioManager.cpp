#include "rvelapch.h"
#define MINIAUDIO_IMPLEMENTATION
#include "AudioManager.h"
#include "json.hpp"

using namespace rv;

static void EmitterEffectNodeProcess(
    ma_node* pNode,
    const float** ppFramesIn,
    ma_uint32* pFrameCountIn,
    float** ppFramesOut,
    ma_uint32* pFrameCountOut)
{
    auto* node = reinterpret_cast<EmitterEffectNode*>(pNode);
    if (!node || !node->instance || !ppFramesIn || !ppFramesOut || !ppFramesIn[0] || !ppFramesOut[0])
    {
        *pFrameCountIn = 0;
        *pFrameCountOut = 0;
        return;
    }

    ma_uint32 frameCount = std::min(*pFrameCountIn, *pFrameCountOut);
    if (frameCount == 0)
    {
        *pFrameCountIn = 0;
        *pFrameCountOut = 0;
        return;
    }

    ma_uint32 channels = ma_node_get_output_channels(pNode, 0);
    ma_uint32 sampleRate = ma_engine_get_sample_rate(AudioManager::Get().GetEngine());

    node->instance->ProcessEffects(ppFramesIn[0], ppFramesOut[0], frameCount, channels, sampleRate);

    *pFrameCountIn = frameCount;
    *pFrameCountOut = frameCount;
}

static ma_node_vtable s_EmitterEffectNodeVTable =
{
    EmitterEffectNodeProcess,
    nullptr,
    1,
    1,
    0
};

AudioManager::AudioManager()
{
    ma_engine_config cfg = ma_engine_config_init();
    cfg.listenerCount = 1;
    ma_result result = ma_engine_init(&cfg, &m_Engine);
    assert(result == MA_SUCCESS);

    CreateMasterBus();
}

AudioManager::~AudioManager()
{
    StopAllInstances();
    m_Busses.clear();
    ma_engine_uninit(&m_Engine);
}

AudioInstance* AudioManager::GetInstance(uint32_t instanceID)
{
    if (instanceID == UINT32_MAX) return nullptr;
    auto it = m_Instances.find(instanceID);
    return (it != m_Instances.end()) ? &it->second : nullptr;
}

const AudioInstance* AudioManager::GetInstance(uint32_t instanceID) const
{
    if (instanceID == UINT32_MAX) return nullptr;
    auto it = m_Instances.find(instanceID);
    return (it != m_Instances.end()) ? &it->second : nullptr;
}

void AudioManager::UninitInstance(AudioInstance& inst)
{
    if (inst.effectNodeInitialized)
    {
        ma_node_uninit(&inst.effectNode.base, nullptr);
        inst.effectNodeInitialized = false;
    }
    ma_sound_uninit(&inst.sound);
    if (inst.usesDecoder)
    {
        ma_decoder_uninit(&inst.decoder);
        inst.usesDecoder = false;
    }
}

ma_attenuation_model AudioManager::ToMA(AttenuationModel model)
{
    switch (model)
    {
    case AttenuationModel::None: return ma_attenuation_model_none;
    case AttenuationModel::Inverse: return ma_attenuation_model_inverse;
    case AttenuationModel::Linear: return ma_attenuation_model_linear;
    case AttenuationModel::Exponential: return ma_attenuation_model_exponential;
    default: return ma_attenuation_model_inverse;
    }
}

void AudioManager::CreateMasterBus()
{
    auto master = std::make_unique<AudioBus>(&m_Engine, nullptr);
    master->SetID(0);
    master->SetName("Master");
    m_MasterBus = master.get();
    m_Busses.push_back(std::move(master));
}

uint32_t AudioManager::CreateInstance(const AudioEmitterDesc& desc)
{
    if (!desc.clip || !desc.clip->IsValid())
        return UINT32_MAX;

    uint32_t id = m_NextInstanceID++;
    AudioInstance& instance = m_Instances[id];
    instance.clip = desc.clip;

    AudioBus* bus = GetBus(desc.busID);
    if (!bus)
        bus = m_MasterBus;
    instance.busID = bus->GetID();

    if (desc.clip->InitDataSource(&instance.bufferRef, &instance.decoder, &instance.usesDecoder) != MA_SUCCESS)
    {
        m_Instances.erase(id);
        return UINT32_MAX;
    }

    ma_node_graph* nodeGraph = ma_engine_get_node_graph(&m_Engine);
    ma_uint32 channels = ma_engine_get_channels(&m_Engine);

    ma_node_config nodeConfig = ma_node_config_init();
    nodeConfig.vtable = &s_EmitterEffectNodeVTable;
    nodeConfig.pInputChannels = &channels;
    nodeConfig.pOutputChannels = &channels;

    ma_result result = ma_node_init(nodeGraph, &nodeConfig, nullptr, &instance.effectNode.base);
    if (result != MA_SUCCESS)
    {
        if (instance.usesDecoder) ma_decoder_uninit(&instance.decoder);
        m_Instances.erase(id);
        return UINT32_MAX;
    }
    instance.effectNode.instance = &instance;
    instance.effectNodeInitialized = true;
    instance.effectChain.SetEffects(desc.effects);

    result = ma_node_attach_output_bus(&instance.effectNode.base, 0, bus->GetGroup(), 0);
    if (result != MA_SUCCESS)
    {
        ma_node_uninit(&instance.effectNode.base, nullptr);
        instance.effectNodeInitialized = false;
        if (instance.usesDecoder) ma_decoder_uninit(&instance.decoder);
        m_Instances.erase(id);
        return UINT32_MAX;
    }

    ma_data_source* dataSource = instance.usesDecoder
        ? reinterpret_cast<ma_data_source*>(&instance.decoder)
        : reinterpret_cast<ma_data_source*>(&instance.bufferRef);

    result = ma_sound_init_from_data_source(
        &m_Engine,
        dataSource,
        0,
        nullptr,
        &instance.sound
    );

    if (result != MA_SUCCESS)
    {
        ma_node_uninit(&instance.effectNode.base, nullptr);
        instance.effectNodeInitialized = false;
        if (instance.usesDecoder) ma_decoder_uninit(&instance.decoder);
        m_Instances.erase(id);
        return UINT32_MAX;
    }

    ma_node_attach_output_bus(&instance.sound, 0, &instance.effectNode.base, 0);

    ma_sound_set_volume(&instance.sound, desc.volume);
    ma_sound_set_pitch(&instance.sound, desc.pitch);
    ma_sound_set_looping(&instance.sound, desc.loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_spatialization_enabled(&instance.sound, desc.spatial ? MA_TRUE : MA_FALSE);
    ma_sound_set_attenuation_model(&instance.sound, ToMA(desc.attenuationModel));
    ma_sound_set_min_distance(&instance.sound, desc.minDistance);
    ma_sound_set_max_distance(&instance.sound, desc.maxDistance);
    ma_sound_set_rolloff(&instance.sound, desc.rolloff);
    ma_sound_set_doppler_factor(&instance.sound, desc.doppler ? desc.dopplerFactor : 0.0f);

    return id;
}

void AudioManager::DestroyInstance(uint32_t instanceID)
{
    if (instanceID == UINT32_MAX) return;

    auto it = m_Instances.find(instanceID);
    if (it != m_Instances.end())
    {
        UninitInstance(it->second);
        m_Instances.erase(it);
    }
}

void AudioManager::StopAllInstances()
{
    for (auto& [id, inst] : m_Instances)
    {
        UninitInstance(inst);
    }
    m_Instances.clear();
    m_NextInstanceID = 0;
}

void AudioManager::Play(uint32_t instanceID)
{
    if (auto* inst = GetInstance(instanceID))
    {
        ma_sound_stop(&inst->sound);
        ma_sound_seek_to_pcm_frame(&inst->sound, 0);
        ma_sound_start(&inst->sound);
        inst->state = PlaybackState::Playing;
    }
}

void AudioManager::Stop(uint32_t instanceID)
{
    if (auto* inst = GetInstance(instanceID))
    {
        ma_sound_stop(&inst->sound);
        ma_sound_seek_to_pcm_frame(&inst->sound, 0);
        inst->state = PlaybackState::Stopped;
    }
}

void AudioManager::Pause(uint32_t instanceID)
{
    if (auto* inst = GetInstance(instanceID))
    {
        if (inst->state == PlaybackState::Playing)
        {
            ma_sound_stop(&inst->sound);
            inst->state = PlaybackState::Paused;
        }
    }
}

void AudioManager::Resume(uint32_t instanceID)
{
    if (auto* inst = GetInstance(instanceID))
    {
        if (inst->state == PlaybackState::Paused)
        {
            ma_sound_start(&inst->sound);
            inst->state = PlaybackState::Playing;
        }
    }
}

bool AudioManager::IsPlaying(uint32_t instanceID) const
{
    if (const auto* inst = GetInstance(instanceID))
        return inst->state == PlaybackState::Playing && ma_sound_is_playing(&inst->sound) == MA_TRUE;
    return false;
}

bool AudioManager::IsPaused(uint32_t instanceID) const
{
    if (const auto* inst = GetInstance(instanceID))
        return inst->state == PlaybackState::Paused;
    return false;
}

void AudioManager::Seek(uint32_t instanceID, float seconds)
{
    if (auto* inst = GetInstance(instanceID))
    {
        ma_uint32 sampleRate = 0;
        ma_sound_get_data_format(&inst->sound, nullptr, nullptr, &sampleRate, nullptr, 0);
        if (sampleRate > 0)
        {
            ma_uint64 frame = static_cast<ma_uint64>(seconds * sampleRate);
            ma_sound_seek_to_pcm_frame(&inst->sound, frame);
        }
    }
}

float AudioManager::GetPlaybackPosition(uint32_t instanceID) const
{
    if (const auto* inst = GetInstance(instanceID))
    {
        float cursor = 0.0f;
        ma_sound_get_cursor_in_seconds(&inst->sound, &cursor);
        return cursor;
    }
    return 0.0f;
}

void AudioManager::SetVolume(uint32_t instanceID, float volume)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_volume(&inst->sound, volume);
}

void AudioManager::SetPitch(uint32_t instanceID, float pitch)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_pitch(&inst->sound, pitch);
}

void AudioManager::SetLoop(uint32_t instanceID, bool loop)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_looping(&inst->sound, loop ? MA_TRUE : MA_FALSE);
}

void AudioManager::SetSpatial(uint32_t instanceID, bool spatial)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_spatialization_enabled(&inst->sound, spatial ? MA_TRUE : MA_FALSE);
}

void AudioManager::SetPosition(uint32_t instanceID, const glm::vec3& pos)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_position(&inst->sound, pos.x, pos.y, pos.z);
}

void AudioManager::SetVelocity(uint32_t instanceID, const glm::vec3& vel)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_velocity(&inst->sound, vel.x, vel.y, vel.z);
}

void AudioManager::SetListenerPosition(const glm::vec3& pos)
{
    m_ListenerPosition = pos;
    ma_engine_listener_set_position(&m_Engine, 0, pos.x, pos.y, pos.z);
}

void AudioManager::SetListenerDirection(const glm::vec3& forward, const glm::vec3& up)
{
    ma_engine_listener_set_direction(&m_Engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&m_Engine, 0, up.x, up.y, up.z);
}

void AudioManager::SetListenerVelocity(const glm::vec3& vel)
{
    ma_engine_listener_set_velocity(&m_Engine, 0, vel.x, vel.y, vel.z);
}

void AudioManager::SetAttenuationModel(uint32_t instanceID, AttenuationModel model)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_attenuation_model(&inst->sound, ToMA(model));
}

void AudioManager::SetMinDistance(uint32_t instanceID, float minDist)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_min_distance(&inst->sound, minDist);
}

void AudioManager::SetMaxDistance(uint32_t instanceID, float maxDist)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_max_distance(&inst->sound, maxDist);
}

void AudioManager::SetRolloff(uint32_t instanceID, float rolloff)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_rolloff(&inst->sound, rolloff);
}

void AudioManager::SetDopplerFactor(uint32_t instanceID, float factor)
{
    if (auto* inst = GetInstance(instanceID))
        ma_sound_set_doppler_factor(&inst->sound, factor);
}

AudioBus* AudioManager::CreateBus()
{
    auto bus = std::make_unique<AudioBus>(&m_Engine, nullptr);

    bus->SetID(m_NextBusID);
    bus->SetName("Bus " + std::to_string(m_NextBusID));
    bus->SetParentBusID(m_MasterBus->GetID());

    AudioBus* result = bus.get();

    m_Busses.push_back(std::move(bus));

    m_NextBusID++;

    return result;
}

bool AudioManager::SetParentBus(uint32_t busID, uint32_t parentBusID)
{
    AudioBus* bus = GetBus(busID);
    AudioBus* parent = GetBus(parentBusID);

    if (!bus || !parent)
        return false;

    if (bus == parent)
        return false;

    ma_node_detach_output_bus(
        bus->GetOutputNode(),
        0
    );

    ma_node_attach_output_bus(
        bus->GetOutputNode(),
        0,
        parent->GetGroup(),
        0
    );

    bus->SetParentBusID(parentBusID);

    return true;
}

void AudioManager::SetBus(uint32_t instanceID, uint32_t busID)
{
    AudioInstance* instance = GetInstance(instanceID);
    AudioBus* bus = GetBus(busID);

    if (!instance || !bus)
        return;

    if (instance->effectNodeInitialized)
    {
        ma_node_detach_output_bus(
            &instance->effectNode.base,
            0
        );
        ma_node_attach_output_bus(
            &instance->effectNode.base,
            0,
            bus->GetGroup(),
            0
        );
    }
    else
    {
        ma_node_detach_output_bus(
            &instance->sound,
            0
        );
        ma_node_attach_output_bus(
            &instance->sound,
            0,
            bus->GetGroup(),
            0
        );
    }

    instance->busID = busID;
}

void AudioManager::AddBusEffect(uint32_t busID, std::shared_ptr<AudioEffect> effect)
{
    if (auto* bus = GetBus(busID))
        bus->AddEffect(effect);
}

void AudioManager::RemoveBusEffect(uint32_t busID, size_t index)
{
    if (auto* bus = GetBus(busID))
        bus->RemoveEffect(index);
}

void AudioManager::AddEmitterEffect(uint32_t instanceID, std::shared_ptr<AudioEffect> effect)
{
    if (!effect) return;
    if (auto* inst = GetInstance(instanceID))
        inst->effectChain.Add(std::move(effect));
}

void AudioManager::RemoveEmitterEffect(uint32_t instanceID, size_t index)
{
    if (auto* inst = GetInstance(instanceID))
        inst->effectChain.Remove(index);
}

void AudioManager::ClearEmitterEffects(uint32_t instanceID)
{
    if (auto* inst = GetInstance(instanceID))
        inst->effectChain.Clear();
}

json AudioManager::SaveBusLayout()
{
    json busesJson = json::array();
    for (const auto& bus : AudioManager::Get().GetBusses())
    {
        json b;
        b["id"] = bus->GetID();
        b["parentId"] = bus->GetParentBusID();
        b["name"] = bus->GetName();
        b["volume"] = AudioManager::Get().GetBusVolume(bus->GetID());
        b["effects"] = bus->SerializeEffects();
        busesJson.push_back(b);
    }
    return busesJson;
}

void AudioManager::LoadBusLayout(const std::string& jsonStr)
{
    if (jsonStr.empty()) return;

    nlohmann::json jLayout = nlohmann::json::parse(jsonStr);

    std::vector<uint32_t> busesToDestroy;
    for (const auto& bus : m_Busses)
    {
        if (bus->GetID() != 0)
            busesToDestroy.push_back(bus->GetID());
    }
    for (uint32_t id : busesToDestroy)
    {
        DestroyBus(id);
    }

    uint32_t highestID = 0;

    for (const auto& bJson : jLayout)
    {
        uint32_t id = bJson.value("id", 0);
        std::string name = bJson.value("name", "UnknownBus");
        float volume = bJson.value("volume", 1.0f);

        if (id == 0)
        {
            m_Busses[0]->SetName(name);
            SetBusVolume(0, volume);
            if (bJson.contains("effects"))
                m_Busses[0]->DeserializeEffects(bJson["effects"]);
            continue;
        }

        AudioBus* newBus = CreateBus();
        newBus->SetID(id);
        newBus->SetName(name);
        SetBusVolume(id, volume);
        if (bJson.contains("effects"))
            newBus->DeserializeEffects(bJson["effects"]);

        if (id > highestID) highestID = id;
    }

    for (const auto& bJson : jLayout)
    {
        uint32_t id = bJson.value("id", 0);
        uint32_t parentId = bJson.value("parentId", 0);

        if (id != 0)
        {
            SetParentBus(id, parentId);
        }
    }

    if (highestID >= m_NextBusID)
    {
        m_NextBusID = highestID + 1;
    }
}

bool AudioManager::DestroyBus(uint32_t busID)
{
    if (busID == 0) return false;

    for (auto& bus : m_Busses)
    {
        if (bus->GetParentBusID() == busID)
        {
            SetParentBus(bus->GetID(), 0);
        }
    }

    auto it = std::find_if(
        m_Busses.begin(),
        m_Busses.end(),
        [busID](const std::unique_ptr<AudioBus>& bus)
        {
            return bus->GetID() == busID;
        }
    );

    if (it == m_Busses.end())
        return false;

    m_Busses.erase(it);
    return true;
}

AudioBus* AudioManager::GetBus(uint32_t id)
{
    auto it = std::find_if(
        m_Busses.begin(),
        m_Busses.end(),
        [id](const auto& bus)
        {
            return bus->GetID() == id;
        }
    );

    return it != m_Busses.end() ? it->get() : nullptr;
}

int AudioManager::GetBusID(const std::string& name)
{
    auto it = std::find_if(
        m_Busses.begin(),
        m_Busses.end(),
        [&name](const auto& bus)
        {
            return bus->GetName() == name;
        }
    );

    return it != m_Busses.end() ? it->get()->GetID() : -1;
}

void AudioManager::SetBusVolume(uint32_t busID, float volume)
{
    AudioBus* bus = GetBus(busID);
    if (!bus) return;

    ma_sound_group_set_volume(bus->GetGroup(), volume);
}

float AudioManager::GetBusVolume(uint32_t busID)
{
    AudioBus* bus = GetBus(busID);
    if (!bus) return 0.0f;

    return ma_sound_group_get_volume(bus->GetGroup());
}

PlaybackState AudioManager::GetPlaybackState(uint32_t instanceID) const
{
    if (const auto* inst = GetInstance(instanceID))
        return inst->state;
    return PlaybackState::Stopped;
}

void AudioManager::SyncState(uint32_t instanceID)
{
    if (auto* inst = GetInstance(instanceID))
    {
        if (inst->state == PlaybackState::Playing &&
            ma_sound_at_end(&inst->sound) == MA_TRUE)
        {
            inst->state = PlaybackState::Finished;
        }
    }
}

void AudioManager::UpdateListener(const AudioListenerData& listener)
{
    SetListenerPosition(listener.position);
    SetListenerDirection(listener.forward, listener.up);
    SetListenerVelocity(listener.velocity);
}
