#pragma once

#include "Asset/Types/TerrainAsset.h"
#include "Scene/Scene.h"
#include <glm/glm.hpp>

namespace rv {

class TerrainPaintUI
{
public:
    static void DrawBrush();
    static void DrawLayers(Scene& scene, TerrainAsset& asset);
};

}
