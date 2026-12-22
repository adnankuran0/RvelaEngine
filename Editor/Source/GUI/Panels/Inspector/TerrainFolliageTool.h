#pragma once

#include "Asset/Types/TerrainAsset.h"
#include "Scene/Scene.h"
#include <glm/glm.hpp>

namespace rv {

class TerrainFolliageTool
{
public:
    static void ApplyFolliageDab(TerrainAsset& asset, const glm::vec3& centerLocal, float localRadius, float dt, bool invert);
    static void ApplyPropDab(TerrainAsset& asset, const glm::vec3& centerLocal, float localRadius, bool invert);
    static void DrawFolliageBrush();
    static void DrawFolliagePrototypes(Scene& scene, TerrainAsset& asset);
    static void DrawPropBrush();
    static void DrawPropPrototypes(Scene& scene, TerrainAsset& asset);
};

}
