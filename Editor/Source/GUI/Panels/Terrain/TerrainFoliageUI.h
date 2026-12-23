#pragma once

#include "Asset/Types/TerrainAsset.h"
#include "Scene/Scene.h"
#include <glm/glm.hpp>

namespace rv {

class TerrainFoliageUI
{
public:
    static void DrawFolliageBrush();
    static void DrawFolliagePrototypes(Scene& scene, TerrainAsset& asset);
    static void DrawPropBrush();
    static void FlushPropPhysics();
    static void DrawPropPrototypes(Scene& scene, TerrainAsset& asset);
};

}
