#include "rvelapch.h"
#include "sol/sol.hpp"
#include "ComponentBindings.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Script/ComponentHandle.h"

using namespace rv;

using TerrainHandle = ComponentHandle<TerrainComponent>;

void LuaBindings::RegisterTerrainComponents(sol::state& lua)
{
    lua.new_usertype<TerrainHandle>("TerrainComponent",
        "IsValid", &TerrainHandle::IsValid,
        "castShadows", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->castShadows : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->castShadows = v; }
        ),
        "receiveShadows", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->receiveShadows : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->receiveShadows = v; }
        ),
        "drawGrass", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->drawGrass : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->drawGrass = v; }
        ),
        "drawTrees", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->drawTrees : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->drawTrees = v; }
        ),
        "windDirectionDeg", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->windDirectionDeg : 0.0f; },
            [](TerrainHandle& h, float v) { if (auto* c = h.Get()) c->windDirectionDeg = v; }
        ),
        "globalWindMultiplier", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->globalWindMultiplier : 1.0f; },
            [](TerrainHandle& h, float v) { if (auto* c = h.Get()) c->globalWindMultiplier = std::max(0.0f, v); }
        ),
        "GetHeightAt", [](TerrainHandle& h, float worldX, float worldZ) -> float {
            auto* c = h.Get();
            if (!c || !h.entity.HasComponent<TransformComponent>())
                return 0.0f;
            return c->GetHeightAt(h.entity.GetComponent<TransformComponent>(), worldX, worldZ);
        },
        "GetNormalAt", [](TerrainHandle& h, float worldX, float worldZ) -> glm::vec3 {
            auto* c = h.Get();
            if (!c || !h.entity.HasComponent<TransformComponent>())
                return glm::vec3(0.0f, 1.0f, 0.0f);
            return c->GetNormalAt(h.entity.GetComponent<TransformComponent>(), worldX, worldZ);
        },
        "GetDominantLayerAt", [](TerrainHandle& h, float worldX, float worldZ) -> int {
            auto* c = h.Get();
            if (!c || !h.entity.HasComponent<TransformComponent>())
                return 0;
            return c->GetDominantLayerAt(h.entity.GetComponent<TransformComponent>(), worldX, worldZ);
        },
        "GetLayerName", [](TerrainHandle& h, int layerIndex) -> std::string {
            auto* c = h.Get();
            if (!c) return "";
            auto asset = c->GetTerrainAsset();
            if (!asset || layerIndex < 0 || layerIndex >= static_cast<int>(MAX_TERRAIN_LAYERS))
                return "";
            return asset->GetLayer(static_cast<size_t>(layerIndex)).name;
        }
    );
}
