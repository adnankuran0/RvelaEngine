#pragma once

#include <cstdint>

namespace rv {

class Scene;

class SceneBaker
{
public:
    static uint32_t BakeStaticShadows(Scene& scene);
    static uint32_t BakeAllReflectionProbes(Scene& scene);
    static void BakeEnvironment(Scene& scene);
};

}
