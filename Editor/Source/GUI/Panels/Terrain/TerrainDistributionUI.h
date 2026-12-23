#pragma once

#include <cstddef>

namespace rv {

class Scene;
class TerrainAsset;

class TerrainDistributionUI
{
public:
    static void DrawFolliage(Scene& scene, TerrainAsset& asset, size_t prototype);
    static void DrawProps(Scene& scene, TerrainAsset& asset, size_t prototype);
};

}
