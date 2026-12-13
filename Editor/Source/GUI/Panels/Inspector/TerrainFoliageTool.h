#pragma once

#include "Asset/Types/TerrainAsset.h"
#include "Scene/Scene.h"
#include <glm/glm.hpp>

namespace rv {

class TerrainFoliageTool
{
public:
    static void ApplyGrassDab(TerrainAsset& asset, const glm::vec3& centerLocal, float localRadius, float dt, bool invert);
    static void ApplyTreeDab(TerrainAsset& asset, const glm::vec3& centerLocal, float localRadius, bool invert);
    static void DrawGrassTab(Scene& scene, TerrainAsset& asset);
    static void DrawTreesTab(Scene& scene, TerrainAsset& asset);
};

}
