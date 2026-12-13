#pragma once

#include "Asset/Types/TerrainAsset.h"
#include <glm/glm.hpp>

namespace rv {

class TerrainSculptToolUI
{
public:
    static void ApplyDab(TerrainAsset& asset, const glm::vec3& centerLocal, float localRadius, float dt, bool invert);
    static void DrawTab(TerrainAsset& asset);
};

}
