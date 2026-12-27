#pragma once
#include "Asset/Asset.h"
#include "Asset/AssetUUID.h"
#include "Math/AABB.h"
#include "Core/GraphicsTypes.h"
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include <array>
#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>

namespace rv {

constexpr size_t MAX_TERRAIN_LAYERS = 8;
constexpr size_t MAX_TERRAIN_GRASS_PROTOTYPES = 16;
constexpr size_t MAX_TERRAIN_TREE_PROTOTYPES = 32;

constexpr uint32_t TREE_GRID_SIDE = 8;
constexpr uint32_t TREE_GRID_COUNT = TREE_GRID_SIDE * TREE_GRID_SIDE;

struct TerrainTreeCell
{
    std::vector<uint32_t> indices;
    std::array<uint32_t, MAX_TERRAIN_TREE_PROTOTYPES> counts{};
    uint64_t renderRevision = 1;
    uint64_t physicsRevision = 1;
};

struct TerrainDirtyRect
{
    uint32_t minX = 0;
    uint32_t minZ = 0;
    uint32_t maxX = 0;
    uint32_t maxZ = 0;
    bool valid = false;

    void Expand(uint32_t x0, uint32_t z0, uint32_t x1, uint32_t z1)
    {
        if (!valid)
        {
            minX = x0;
            minZ = z0;
            maxX = x1;
            maxZ = z1;
            valid = true;
        }
        else
        {
            minX = std::min(minX, x0);
            minZ = std::min(minZ, z0);
            maxX = std::max(maxX, x1);
            maxZ = std::max(maxZ, z1);
        }
    }

    void Clear()
    {
        minX = minZ = maxX = maxZ = 0;
        valid = false;
    }
};

struct TerrainLayer
{
    std::string name = "Layer";
    bool enabled = false;

    AssetUUID albedoTextureUUID = AssetUUID::Invalid();
    AssetUUID normalTextureUUID = AssetUUID::Invalid();
    AssetUUID armTextureUUID = AssetUUID::Invalid();
    AssetUUID roughnessTextureUUID = AssetUUID::Invalid();
    AssetUUID metallicTextureUUID = AssetUUID::Invalid();
    AssetUUID heightTextureUUID = AssetUUID::Invalid();

    glm::vec4 tintColor = glm::vec4(1.0f);
    glm::vec2 tileSize = glm::vec2(4.0f, 4.0f);
    glm::vec2 tileOffset = glm::vec2(0.0f);

    float normalScale = 1.0f;
    float roughness = 0.85f;
    float metallic = 0.0f;
    float ao = 1.0f;
    float heightBlendStrength = 0.5f;

    bool useTriplanar = true;
    float triplanarSharpness = 4.0f;

    bool autoBySlope = false;
    float minSlopeDeg = 28.0f;
    float maxSlopeDeg = 90.0f;
    float slopeBlendDeg = 8.0f;

    nlohmann::json Serialize() const;
    void Deserialize(const nlohmann::json& j);
};

struct TerrainGrassPrototype
{
    std::string name = "Grass";
    AssetUUID prefabUUID = AssetUUID::Invalid();
    AssetUUID meshUUID = AssetUUID::Invalid();
    AssetUUID albedoTextureUUID = AssetUUID::Invalid();
    AssetUUID materialUUID = AssetUUID::Invalid();

    glm::vec4 baseColor = glm::vec4(0.24f, 0.48f, 0.16f, 1.0f);
    glm::vec4 tipColor = glm::vec4(0.46f, 0.70f, 0.24f, 1.0f);
    glm::vec4 dryColor = glm::vec4(0.58f, 0.54f, 0.24f, 1.0f);
    float albedoTintStrength = 0.25f;
    float translucency = 0.35f;

    float minWidth = 0.6f;
    float maxWidth = 1.0f;
    float minHeight = 0.5f;
    float maxHeight = 1.1f;

    float positionJitter = 0.90f;
    float rotationRandomness = 1.0f;
    float tiltRandomness = 0.25f;
    float colorRandomness = 0.25f;

    float densityMultiplier = 2.0f;
    float maxDistance = 80.0f;
    float fadeRange = 15.0f;
    float windStrength = 0.35f;
    float windSpeed = 1.5f;
    bool enableBending = true;
    float alphaCutoff = 0.35f;

    float minSlopeDeg = 0.0f;
    float maxSlopeDeg = 45.0f;
    bool alignToNormal = true;
    bool castShadows = false;
    float yOffset = 0.0f;
    float groundBlend = 0.0f;
    float groundBlendHeight = 0.45f;
    float clumpStrength = 0.35f;
    float clumpScale = 12.0f;
    bool hiZOcclusion = true;

    nlohmann::json Serialize() const;
    void Deserialize(const nlohmann::json& j);
};

enum class TerrainTreeColliderMode : uint8_t
{
    None = 0,
    Capsule = 1,
    PrefabColliders = 2
};

struct TerrainTreePrototype
{
    std::string name = "Tree";
    AssetUUID prefabUUID = AssetUUID::Invalid();
    AssetUUID meshUUID = AssetUUID::Invalid();
    AssetUUID materialUUID = AssetUUID::Invalid();

    float minScale = 0.85f;
    float maxScale = 1.15f;
    float yOffset = 0.0f;
    float yScale = 1.0f;
    float groundBlend = 0.0f;
    float groundBlendHeight = 0.4f;
    float groundBlendDistance = 45.0f;
    bool groundBlendAlbedoOnly = true;
    float scaleRandomness = 1.0f;
    float maxDistance = 350.0f;
    float impostorDistance = 0.0f;
    int impostorQuality = 0;
    bool impostorParallax = false;
    bool impostorPixelDepth = false;

    float rotationRandomness = 1.0f;
    float tiltRandomness = 0.0f;
    bool randomYaw = true;
    bool fullRotation = false;
    bool alignToNormal = false;
    bool castShadows = true;

    bool hasCollider = true;
    TerrainTreeColliderMode colliderMode = TerrainTreeColliderMode::Capsule;
    float colliderRadius = 0.4f;
    float colliderHalfHeight = 2.0f;
    glm::vec3 colliderOffset = glm::vec3(0.0f, 2.0f, 0.0f);
    bool affectNavMesh = true;

    nlohmann::json Serialize() const;
    void Deserialize(const nlohmann::json& j);
};

struct TerrainTreeInstance
{
    glm::vec2 normalizedXZ{ 0.5f, 0.5f };
    float yawSample = 0.0f;
    float scaleSample = 0.5f;
    glm::vec2 orientationSample{ 0.5f, 0.5f };

    float Scale(const TerrainTreePrototype& proto) const
    {
        return glm::mix(proto.minScale, proto.maxScale, glm::mix(0.5f, scaleSample, proto.scaleRandomness));
    }

    float Yaw(const TerrainTreePrototype& proto) const
    {
        return yawSample * 6.28318530718f * proto.rotationRandomness;
    }

    uint32_t prototypeIndex = 0;
    float verticalOffset = 0.0f;
};

class TerrainAsset : public Asset
{
public:
    explicit TerrainAsset(AssetUUID uuid);

    static uint32_t SanitizeHeightResolution(uint32_t requested);
    static uint32_t SanitizeMapResolution(uint32_t requested);

    void Initialize(uint32_t heightResolution = 513,
                    float worldWidth = 256.0f,
                    float worldLength = 256.0f,
                    float maxHeight = 64.0f,
                    uint32_t splatResolution = 512,
                    uint32_t grassResolution = 512);

    void ResizeHeightmap(uint32_t newHeightResolution);
    void ResizeSplatmaps(uint32_t newSplatResolution);
    void ResizeGrassMaps(uint32_t newGrassResolution);

    void SetDimensions(float worldWidth, float worldLength, float maxHeight);

    uint32_t GetHeightResolution() const { return m_HeightResolution; }
    uint32_t GetQuadCountPerSide() const { return m_HeightResolution > 1 ? m_HeightResolution - 1 : 0; }
    uint32_t GetSplatResolution() const { return m_SplatResolution; }
    uint32_t GetGrassResolution() const { return m_GrassResolution; }

    float GetWorldWidth() const { return m_WorldWidth; }
    float GetWorldLength() const { return m_WorldLength; }
    float GetMaxHeight() const { return m_MaxHeight; }
    AABB GetLocalAABB() const;

    bool IsValid() const { return m_HeightResolution >= 3 && m_Heights.size() == static_cast<size_t>(m_HeightResolution) * m_HeightResolution; }

    const std::vector<float>& GetHeights() const { return m_Heights; }
    std::vector<float>& GetHeightsMutable() { return m_Heights; }

    const std::vector<uint8_t>& GetHoleMask() const { return m_HoleMask; }
    std::vector<uint8_t>& GetHoleMaskMutable() { return m_HoleMask; }

    const std::vector<uint8_t>& GetSplatMap(size_t mapIndex) const { return m_SplatMaps[mapIndex & 1]; }
    std::vector<uint8_t>& GetSplatMapMutable(size_t mapIndex) { return m_SplatMaps[mapIndex & 1]; }

    const std::array<TerrainLayer, MAX_TERRAIN_LAYERS>& GetLayers() const { return m_Layers; }
    std::array<TerrainLayer, MAX_TERRAIN_LAYERS>& GetLayersMutable() { return m_Layers; }
    const TerrainLayer& GetLayer(size_t index) const { return m_Layers[index % MAX_TERRAIN_LAYERS]; }
    TerrainLayer& GetLayerMutable(size_t index) { return m_Layers[index % MAX_TERRAIN_LAYERS]; }

    TextureFilter GetLayerTextureFilter() const { return m_LayerTextureFilter; }
    void SetLayerTextureFilter(TextureFilter filter)
    {
        if (m_LayerTextureFilter != filter)
        {
            m_LayerTextureFilter = filter;
            MarkLayersDirty();
        }
    }

    const std::vector<TerrainGrassPrototype>& GetGrassPrototypes() const { return m_GrassPrototypes; }
    const std::vector<uint8_t>& GetGrassDensityMap(size_t prototypeIndex) const { return m_GrassDensityMaps[prototypeIndex]; }
    std::vector<uint8_t>& GetGrassDensityMapMutable(size_t prototypeIndex) { return m_GrassDensityMaps[prototypeIndex]; }
    size_t AddGrassPrototype(const TerrainGrassPrototype& proto = {});
    void RemoveGrassPrototype(size_t index);
    TerrainGrassPrototype& GetGrassPrototypeMutable(size_t index) { return m_GrassPrototypes[index]; }

    const std::vector<TerrainTreePrototype>& GetTreePrototypes() const { return m_TreePrototypes; }
    std::vector<TerrainTreePrototype>& GetTreePrototypesMutable() { return m_TreePrototypes; }
    size_t AddTreePrototype(const TerrainTreePrototype& proto = {});
    void RemoveTreePrototype(size_t index);

    const std::vector<TerrainTreeInstance>& GetTreeInstances() const { return m_TreeInstances; }
    std::vector<TerrainTreeInstance>& GetTreeInstancesMutable() { return m_TreeInstances; }

    float GetNormalizedHeightTexel(uint32_t x, uint32_t z) const;
    void SetNormalizedHeightTexel(uint32_t x, uint32_t z, float normalizedHeight);

    bool IsHoleCell(uint32_t cellX, uint32_t cellZ) const;
    void SetHoleCell(uint32_t cellX, uint32_t cellZ, bool isHole);
    bool IsHoleAtUV(float u, float v) const;

    glm::vec2 LocalXZToUV(float localX, float localZ) const;
    glm::vec2 UVToLocalXZ(float u, float v) const;

    float SampleNormalizedHeight(float u, float v) const;
    float GetLocalHeightAt(float localX, float localZ) const;
    glm::mat4 GetTreeLocalMatrix(const TerrainTreePrototype& proto, const TerrainTreeInstance& inst) const;
    glm::mat3 GetTreeRotation(const TerrainTreePrototype& proto, const TerrainTreeInstance& inst) const;
    glm::vec3 GetLocalNormalAt(float localX, float localZ) const;
    int GetDominantLayerAtUV(float u, float v) const;
    int GetDominantLayerAtLocal(float localX, float localZ) const;
    float SampleLayerWeightAtUV(float u, float v, int layerIndex) const;

    bool RaycastLocal(const glm::vec3& rayOriginLocal,
                      const glm::vec3& rayDirLocal,
                      float maxDistance,
                      float& outT,
                      glm::vec3& outHitLocal,
                      bool ignoreHoles = false) const;

    void MarkHeightsDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ);
    void MarkAllHeightsDirty();
    void MarkHolesDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ);
    void MarkAllHolesDirty();
    void MarkSplatsDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ);
    void MarkAllSplatsDirty();
    void MarkLayersDirty() { ++m_LayerRevision; m_AssetDirty = true; }
    void MarkGrassDirty() { ++m_GrassRevision; m_AssetDirty = true; }
    void MarkTreesDirty();
    void InsertTree(size_t index, const TerrainTreeInstance& instance);
    void EraseTree(size_t index);
    void MarkTreeAppearanceDirty() { ++m_TreeRevision; m_AssetDirty = true; }
    void MarkTreeTransformDirty(size_t prototype);
    void MarkTreePhysicsDirty(size_t prototype);
    void MarkTreeSourcesDirty();
    void MarkTreeMaterialsDirty() { ++m_TreeSourceRevision; MarkTreeAppearanceDirty(); }
    uint64_t GetTreeShapeRevision() const { return m_TreeShapeRevision; }
    uint64_t GetTreeSourceRevision() const { return m_TreeSourceRevision; }
    uint64_t GetTreePhysicsRevision() const { return m_TreePhysicsRevision; }
    const auto& GetTreeCells() const { return m_TreeCells; }
    static uint32_t TreeCellAxis(float uv);

    uint64_t GetHeightRevision() const { return m_HeightRevision; }
    uint64_t GetHoleRevision() const { return m_HoleRevision; }
    bool HasAnyHoles() const
    {
        if (m_CachedHoleRevision != m_HoleRevision)
        {
            m_CachedHoleRevision = m_HoleRevision;
            m_HasAnyHoles = false;
            for (uint8_t h : m_HoleMask)
            {
                if (h != 0)
                {
                    m_HasAnyHoles = true;
                    break;
                }
            }
        }
        return m_HasAnyHoles;
    }
    uint64_t GetSplatRevision() const { return m_SplatRevision; }
    uint64_t GetLayerRevision() const { return m_LayerRevision; }
    uint64_t GetGrassRevision() const { return m_GrassRevision; }
    uint64_t GetTreeRevision() const { return m_TreeRevision; }

    const TerrainDirtyRect& GetRenderHeightDirtyRect() const { return m_RenderHeightDirtyRect; }
    void ClearRenderHeightDirtyRect() { m_RenderHeightDirtyRect.Clear(); }

    const TerrainDirtyRect& GetPhysicsHeightDirtyRect() const { return m_PhysicsHeightDirtyRect; }
    void ClearPhysicsHeightDirtyRect() { m_PhysicsHeightDirtyRect.Clear(); }

    const TerrainDirtyRect& GetRenderSplatDirtyRect() const { return m_RenderSplatDirtyRect; }
    void ClearRenderSplatDirtyRect() { m_RenderSplatDirtyRect.Clear(); }

    bool IsAssetDirty() const { return m_AssetDirty; }
    void SetAssetDirty(bool dirty) { m_AssetDirty = dirty; }

    nlohmann::json SerializeMetadataJson() const;
    void DeserializeMetadataJson(const nlohmann::json& j);
    void RebuildDependencies();
    void CopyFrom(const TerrainAsset& other);

private:
    friend class TerrainLoader;
    friend class TerrainSerializer;

    uint32_t m_HeightResolution = 513;
    uint32_t m_SplatResolution = 512;
    uint32_t m_GrassResolution = 512;

    float m_WorldWidth = 256.0f;
    float m_WorldLength = 256.0f;
    float m_MaxHeight = 64.0f;

    std::vector<float> m_Heights;
    std::vector<uint8_t> m_HoleMask;
    std::array<std::vector<uint8_t>, 2> m_SplatMaps;

    std::array<TerrainLayer, MAX_TERRAIN_LAYERS> m_Layers;
    TextureFilter m_LayerTextureFilter = TextureFilter::Default;

    std::vector<TerrainGrassPrototype> m_GrassPrototypes;
    std::vector<std::vector<uint8_t>> m_GrassDensityMaps;

    std::vector<TerrainTreePrototype> m_TreePrototypes;
    std::vector<TerrainTreeInstance> m_TreeInstances;

    uint64_t m_HeightRevision = 1;
    uint64_t m_HoleRevision = 1;
    mutable uint64_t m_CachedHoleRevision = 0;
    mutable bool m_HasAnyHoles = false;
    uint64_t m_SplatRevision = 1;
    uint64_t m_LayerRevision = 1;
    uint64_t m_GrassRevision = 1;
    void IndexTree(uint32_t index);
    void SwapTrees(uint32_t a, uint32_t b);
    std::array<TerrainTreeCell, TREE_GRID_COUNT> m_TreeCells{};
    std::vector<uint32_t> m_TreeSlots;
    uint64_t m_TreeShapeRevision = 1;
    uint64_t m_TreeSourceRevision = 1;
    uint64_t m_TreePhysicsRevision = 1;
    uint64_t m_TreeRevision = 1;

    TerrainDirtyRect m_RenderHeightDirtyRect;
    TerrainDirtyRect m_PhysicsHeightDirtyRect;
    TerrainDirtyRect m_RenderSplatDirtyRect;
    bool m_AssetDirty = false;
};

}
