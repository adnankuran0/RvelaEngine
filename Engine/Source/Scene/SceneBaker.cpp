#include "rvelapch.h"
#include "SceneBaker.h"
#include "Scene.h"
#include "Systems/TransformSystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/ReflectionProbeComponent.h"
#include "Components/TransformComponent.h"
#include "Renderer/ReflectionProbeManager.h"

namespace rv {

uint32_t SceneBaker::BakeAllReflectionProbes(Scene& scene)
{
    scene.GetTransformSystem().Update();
    auto& registry = scene.GetRegistry();
    auto probeView = registry.view<TransformComponent, ReflectionProbeComponent>();
    uint32_t activeProbeCount = 0;

    for (auto e : probeView)
    {
        if (scene.IsEntityActive(e))
        {
            registry.get<ReflectionProbeComponent>(e).isDirty = true;
            activeProbeCount++;
        }
    }

    if (activeProbeCount > 0)
        ReflectionProbeManager::Get().BakeAllDirtyProbes(scene);

    return activeProbeCount;
}

uint32_t SceneBaker::BakeStaticShadows(Scene& scene)
{
    scene.GetTransformSystem().Update();
    auto& registry = scene.GetRegistry();
    uint32_t count = 0;

    for (auto e : registry.view<DirectionalLightComponent>())
    {
        auto& light = registry.get<DirectionalLightComponent>(e);
        if (light.castShadows && light.staticShadow)
        {
            light.shadowDirty = true;
            light.hasBakedShadow = false;
            count++;
        }
    }

    for (auto e : registry.view<PointLightComponent>())
    {
        auto& light = registry.get<PointLightComponent>(e);
        if (light.castShadows && light.staticShadow)
        {
            light.shadowDirty = true;
            count++;
        }
    }

    for (auto e : registry.view<SpotLightComponent>())
    {
        auto& light = registry.get<SpotLightComponent>(e);
        if (light.castShadows && light.staticShadow)
        {
            light.shadowDirty = true;
            count++;
        }
    }

    return count;
}

void SceneBaker::BakeEnvironment(Scene& scene)
{
    scene.GetTransformSystem().Update();
    BakeStaticShadows(scene);
    BakeAllReflectionProbes(scene);
}

}
