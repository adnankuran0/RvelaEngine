#pragma once
#include "Asset/AssetUUID.h"
#include "Asset/Types/TerrainAsset.h"
#include "Asset/AssetManager.h"
#include "Scene/Components/TransformComponent.h"
#include "Core/GraphicsTypes.h"
#include "Math/AABB.h"
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

namespace rv {

using json = nlohmann::json;

struct TerrainComponent
{
    AssetUUID terrainAssetUUID = AssetUUID::Invalid();

    bool castShadows = true;
    bool receiveShadows = true;

    ShadingMode shadingMode = ShadingMode::Lit;
    glm::vec3 toonShadeColor{ 0.5f };
    float toonThreshold = 0.35f;
    float toonSmoothness = 0.10f;
    int toonLightSteps = 3;
    float toonAmbientStrength = 1.0f;
    float toonSpecularStrength = 0.0f;
    float toonNormalStrength = 0.6f;

    float lodDistanceMultiplier = 1.0f;
    int maxLODLevels = 6;
    float antiTilingStrength = 0.75f;
    float triplanarSlopeThreshold = 0.55f;

    bool drawGrass = true;
    bool drawTrees = true;
    int propShadowMaxCascade = 1;
    int foliageShadowMaxCascade = 1;
    float windDirectionDeg = 35.0f;
    float globalWindMultiplier = 1.0f;

    Ref<TerrainAsset> GetTerrainAsset() const
    {
        if (!terrainAssetUUID.IsValid())
        {
            m_CachedAsset.Reset();
            return nullptr;
        }
        if (m_CachedAsset && m_CachedAsset->GetUUID() == terrainAssetUUID)
            return m_CachedAsset;

        m_CachedAsset = AssetManager::Get().GetAsset<TerrainAsset>(terrainAssetUUID);
        return m_CachedAsset;
    }

    void SetTerrainAsset(const AssetUUID& uuid)
    {
        if (terrainAssetUUID != uuid)
        {
            terrainAssetUUID = uuid;
            m_CachedAsset.Reset();
        }
        if (terrainAssetUUID.IsValid() && (!m_CachedAsset || m_CachedAsset->GetUUID() != terrainAssetUUID))
            m_CachedAsset = AssetManager::Get().GetAsset<TerrainAsset>(terrainAssetUUID);
    }

    void ClearTerrainAsset()
    {
        terrainAssetUUID = AssetUUID::Invalid();
        m_CachedAsset.Reset();
    }

    float GetHeightAt(const TransformComponent& transform, float worldX, float worldZ) const;
    glm::vec3 GetNormalAt(const TransformComponent& transform, float worldX, float worldZ) const;
    int GetDominantLayerAt(const TransformComponent& transform, float worldX, float worldZ) const;
    AABB CalculateWorldAABB(const TransformComponent& transform) const;

    json Serialize() const;
    void Deserialize(const json& j);

private:
    mutable Ref<TerrainAsset> m_CachedAsset;
};

}
