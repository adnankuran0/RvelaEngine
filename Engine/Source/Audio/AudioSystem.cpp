#include "rvelapch.h"
#include "Scene/Components/TransformComponent.h"
#include "AudioSystem.h"
#include "Scene/Scene.h"
#include "Scene/Components/AudioEmitterComponent.h"
#include "Asset/AssetManager.h"
#include "AudioManager.h"

using namespace rv;

uint32_t AudioSystem::EnsureInstance(AudioEmitterComponent& comp)
{
    if (comp.instanceID != UINT32_MAX)
        return comp.instanceID;

    comp.audioClip = AssetManager::Get().GetAsset<AudioClipAsset>(comp.audioClipUUID);
    if (!comp.audioClip || !comp.audioClip->IsValid())
        return UINT32_MAX;

    AudioEmitterDesc desc;
    desc.clip = comp.audioClip;
    desc.volume = comp.volume;
    desc.pitch = comp.pitch;
    desc.loop = comp.loop;
    desc.spatial = comp.spatial;
    desc.attenuationModel = comp.attenuationModel;
    desc.minDistance = comp.minDistance;
    desc.maxDistance = comp.maxDistance;
    desc.rolloff = comp.rolloff;
    desc.doppler = comp.doppler;
    desc.dopplerFactor = comp.dopplerFactor;
    desc.busID = comp.busID;
    desc.effects = comp.effects;

    comp.instanceID = AudioManager::Get().CreateInstance(desc);
    return comp.instanceID;
}

void AudioSystem::DestroyInstance(AudioEmitterComponent& comp)
{
    if (comp.instanceID == UINT32_MAX)
        return;

    AudioManager::Get().DestroyInstance(comp.instanceID);
    comp.instanceID = UINT32_MAX;
}

void AudioSystem::PlayEmitter(AudioEmitterComponent& comp)
{
    uint32_t id = EnsureInstance(comp);
    if (id != UINT32_MAX)
        AudioManager::Get().Play(id);
}

void AudioSystem::SetEmitterClip(AudioEmitterComponent& comp, Ref<AudioClipAsset> clip)
{
    if (!clip || !clip->IsValid())
        return;

    DestroyInstance(comp);
    comp.audioClip = clip;
    comp.audioClipUUID = clip->GetUUID();
    EnsureInstance(comp);
}

void AudioSystem::OnStart()
{
    auto& reg = m_Scene.GetRegistry();
    auto view = reg.view<AudioEmitterComponent, TransformComponent>();

    for (auto e : view)
    {
        if (!m_Scene.IsEntityActive(e))
            continue;

        auto& emitter = view.get<AudioEmitterComponent>(e);
        if (emitter.playOnCreate)
            PlayEmitter(emitter);
    }
}

void AudioSystem::OnStop()
{
    auto& reg = m_Scene.GetRegistry();
    auto view = reg.view<AudioEmitterComponent>();
    AudioManager& am = AudioManager::Get();

    for (auto e : view)
    {
        auto& emitter = view.get<AudioEmitterComponent>(e);
        am.Stop(emitter.instanceID);
        DestroyInstance(emitter);
        emitter.prevPosValid = false;
    }

    am.StopAllInstances();
    m_EventQueue.clear();
}

void AudioSystem::Update(float dt)
{
    auto& reg = m_Scene.GetRegistry();
    auto view = reg.view<AudioEmitterComponent, TransformComponent>();
    AudioManager& am = AudioManager::Get();

    for (auto e : view)
    {
        if (!m_Scene.IsEntityActive(e))
            continue;

        auto [emitter, transform] = view.get<AudioEmitterComponent, TransformComponent>(e);
        if (emitter.instanceID == UINT32_MAX)
            continue;

        am.SyncState(emitter.instanceID);

        PlaybackState state = am.GetPlaybackState(emitter.instanceID);
        if (state == PlaybackState::Finished)
        {
            m_EventQueue.push_back({ e, Audio::EventType::FINISHED, emitter.audioClipUUID });
            DestroyInstance(emitter);
            continue;
        }
        else if (state == PlaybackState::Stopped)
        {
            DestroyInstance(emitter);
            continue;
        }

        if (emitter.spatial)
        {
            glm::vec3 worldPos = transform.GetWorldPosition();
            am.SetPosition(emitter.instanceID, worldPos);

            if ((emitter.attenuationModel == AttenuationModel::Inverse ||
                 emitter.attenuationModel == AttenuationModel::Exponential) &&
                emitter.maxDistance > emitter.minDistance)
            {
                float dist = glm::distance(worldPos, am.GetListenerPosition());
                float fadeStart = glm::mix(emitter.minDistance, emitter.maxDistance, 0.85f);
                float fade = 1.0f;
                if (dist > fadeStart)
                {
                    float t = std::clamp((dist - fadeStart) / (emitter.maxDistance - fadeStart), 0.0f, 1.0f);
                    fade = 1.0f - (t * t * (3.0f - 2.0f * t));
                }
                am.SetVolume(emitter.instanceID, emitter.volume * fade);
            }

            if (emitter.doppler)
            {
                if (emitter.prevPosValid && dt > 0.0f)
                {
                    glm::vec3 vel = (worldPos - emitter.prevWorldPos) / dt;
                    am.SetVelocity(emitter.instanceID, vel);
                }
                emitter.prevWorldPos = worldPos;
                emitter.prevPosValid = true;
            }
        }
    }
}

void AudioSystem::BindCallbacks()
{
    m_Scene.GetRegistry().on_destroy<AudioEmitterComponent>().connect<&AudioSystem::OnAudioEmitterDestructed>(this);
}

void AudioSystem::OnAudioEmitterDestructed(entt::registry& reg, entt::entity e)
{
    auto& emitter = reg.get<AudioEmitterComponent>(e);
    DestroyInstance(emitter);
}
