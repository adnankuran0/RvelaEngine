#pragma once
#include "Scene/Scene.h"
#include "Scene/Entity.h"
#include <glm/glm.hpp>

namespace rv {

class TerrainPanel;

class TerrainInspectors
{
public:
    static void Draw(Scene& scene, entt::entity selectedEntity, TerrainPanel& terrainPanel);

    static Entity CreateTerrainEntityWithNewAsset(Scene& scene, const glm::vec3& position = glm::vec3(0.0f));
    static bool SaveDirtyTerrainAssets(Scene& scene);
};

} // namespace rv
