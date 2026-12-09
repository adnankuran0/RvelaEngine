#include "rvelapch.h"
#include "TerrainComponent.h"

namespace rv {

static glm::vec2 WorldXZToTerrainLocal(const TransformComponent& transform, float worldX, float worldZ, float& outOriginY, float& outScaleY)
{
    const glm::mat4 worldMat = transform.GetWorldMatrix();
    const glm::mat4 invWorld = glm::inverse(worldMat);

    outOriginY = worldMat[3][1];
    outScaleY = glm::length(glm::vec3(worldMat[1]));
    if (outScaleY < 1e-6f)
        outScaleY = 1.0f;

    glm::vec4 localPt = invWorld * glm::vec4(worldX, outOriginY, worldZ, 1.0f);
    return glm::vec2(localPt.x, localPt.z);
}

float TerrainComponent::GetHeightAt(const TransformComponent& transform, float worldX, float worldZ) const
{
    Ref<TerrainAsset> asset = GetTerrainAsset();
    if (!asset || !asset->IsValid())
        return transform.GetWorldPosition().y;

    float originY = 0.0f;
    float scaleY = 1.0f;
    glm::vec2 localXZ = WorldXZToTerrainLocal(transform, worldX, worldZ, originY, scaleY);
    float localHeight = asset->GetLocalHeightAt(localXZ.x, localXZ.y);

    glm::vec4 worldSurface = transform.GetWorldMatrix() * glm::vec4(localXZ.x, localHeight, localXZ.y, 1.0f);
    return worldSurface.y;
}

glm::vec3 TerrainComponent::GetNormalAt(const TransformComponent& transform, float worldX, float worldZ) const
{
    Ref<TerrainAsset> asset = GetTerrainAsset();
    if (!asset || !asset->IsValid())
        return glm::vec3(0.0f, 1.0f, 0.0f);

    float originY = 0.0f;
    float scaleY = 1.0f;
    glm::vec2 localXZ = WorldXZToTerrainLocal(transform, worldX, worldZ, originY, scaleY);
    glm::vec3 localNormal = asset->GetLocalNormalAt(localXZ.x, localXZ.y);

    glm::mat3 normalMat = glm::transpose(glm::inverse(glm::mat3(transform.GetWorldMatrix())));
    glm::vec3 worldNormal = normalMat * localNormal;
    float len = glm::length(worldNormal);
    return len > 1e-6f ? (worldNormal / len) : glm::vec3(0.0f, 1.0f, 0.0f);
}

int TerrainComponent::GetDominantLayerAt(const TransformComponent& transform, float worldX, float worldZ) const
{
    Ref<TerrainAsset> asset = GetTerrainAsset();
    if (!asset || !asset->IsValid())
        return 0;

    float originY = 0.0f;
    float scaleY = 1.0f;
    glm::vec2 localXZ = WorldXZToTerrainLocal(transform, worldX, worldZ, originY, scaleY);
    return asset->GetDominantLayerAtLocal(localXZ.x, localXZ.y);
}

AABB TerrainComponent::CalculateWorldAABB(const TransformComponent& transform) const
{
    Ref<TerrainAsset> asset = GetTerrainAsset();
    if (!asset || !asset->IsValid())
    {
        glm::vec3 pos = transform.GetWorldPosition();
        return AABB(pos - glm::vec3(0.5f), pos + glm::vec3(0.5f));
    }

    return asset->GetLocalAABB().CalculateWorldAABB(transform.GetWorldMatrix());
}

json TerrainComponent::Serialize() const
{
    json j;
    if (terrainAssetUUID.IsValid())
        j["terrainAsset"] = terrainAssetUUID.ToString();

    j["castShadows"] = castShadows;
    j["receiveShadows"] = receiveShadows;
    j["lodDistanceMultiplier"] = lodDistanceMultiplier;
    j["maxLODLevels"] = maxLODLevels;
    j["antiTilingStrength"] = antiTilingStrength;
    j["triplanarSlopeThreshold"] = triplanarSlopeThreshold;
    j["drawGrass"] = drawGrass;
    j["drawTrees"] = drawTrees;
    j["propShadowMaxCascade"] = propShadowMaxCascade;
    j["foliageShadowMaxCascade"] = foliageShadowMaxCascade;
    j["windDirectionDeg"] = windDirectionDeg;
    j["globalWindMultiplier"] = globalWindMultiplier;
    return j;
}

void TerrainComponent::Deserialize(const json& j)
{
    if (j.contains("terrainAsset") && j["terrainAsset"].is_string())
        terrainAssetUUID = AssetUUID::FromString(j["terrainAsset"].get<std::string>());
    else
        terrainAssetUUID = AssetUUID::Invalid();

    m_CachedAsset.Reset();
    if (terrainAssetUUID.IsValid())
        m_CachedAsset = AssetManager::Get().GetAsset<TerrainAsset>(terrainAssetUUID);

    castShadows = j.value("castShadows", castShadows);
    receiveShadows = j.value("receiveShadows", receiveShadows);
    lodDistanceMultiplier = std::max(0.1f, j.value("lodDistanceMultiplier", lodDistanceMultiplier));
    maxLODLevels = std::clamp(j.value("maxLODLevels", maxLODLevels), 1, 10);
    antiTilingStrength = std::clamp(j.value("antiTilingStrength", antiTilingStrength), 0.0f, 1.0f);
    triplanarSlopeThreshold = std::clamp(j.value("triplanarSlopeThreshold", triplanarSlopeThreshold), 0.0f, 1.0f);
    drawGrass = j.value("drawGrass", drawGrass);
    drawTrees = j.value("drawTrees", drawTrees);
    propShadowMaxCascade = std::clamp(j.value("propShadowMaxCascade", propShadowMaxCascade), -1, MaxShadowCascades - 1);
    foliageShadowMaxCascade = std::clamp(j.value("foliageShadowMaxCascade", foliageShadowMaxCascade), -1, MaxShadowCascades - 1);
    windDirectionDeg = j.value("windDirectionDeg", windDirectionDeg);
    globalWindMultiplier = std::max(0.0f, j.value("globalWindMultiplier", globalWindMultiplier));
}

}
