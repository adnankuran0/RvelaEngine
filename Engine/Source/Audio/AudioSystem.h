#pragma once
#include <cstdint>
#include <vector>
#include "entt/entt.h"
#include "AudioEvent.h"
#include "Core/Ref.h"

namespace rv {

class Scene;
class AudioClipAsset;
struct AudioEmitterComponent;

class AudioSystem
{
public:
    AudioSystem(Scene& scene) : m_Scene(scene) { BindCallbacks(); }

    void OnStart();
    void OnStop();
    void Update(float dt);

    static uint32_t EnsureInstance(AudioEmitterComponent& comp);
    static void DestroyInstance(AudioEmitterComponent& comp);
    static void PlayEmitter(AudioEmitterComponent& comp);
    static void SetEmitterClip(AudioEmitterComponent& comp, Ref<AudioClipAsset> clip);

    std::vector<Audio::AudioDispatchEvent> FlushEvents()
    {
        return std::move(m_EventQueue);
    }

private:
    void BindCallbacks();
    void OnAudioEmitterDestructed(entt::registry& reg, entt::entity e);

    std::vector<Audio::AudioDispatchEvent> m_EventQueue;
    Scene& m_Scene;
};

}
