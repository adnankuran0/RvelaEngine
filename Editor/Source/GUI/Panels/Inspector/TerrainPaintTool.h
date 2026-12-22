#pragma once

#include "Asset/Types/TerrainAsset.h"
#include "Scene/Scene.h"
#include <glm/glm.hpp>

namespace rv {

class TerrainPaintTool
{
public:
    static void ApplyDab(TerrainAsset& asset, const glm::vec3& centerLocal, float localRadius, float dt, bool invert);
    static void DrawBrush();
    static void DrawLayers(Scene& scene, TerrainAsset& asset);
};

}
