#pragma once
#include "GLAD/gl.h"
#include "Core/Ref.h"
#include "Asset/AssetUUID.h"
#include "Asset/Types/TerrainAsset.h"
#include "Asset/Types/MeshAsset.h"
#include "Asset/Types/MaterialAsset.h"
#include "Asset/Types/PrefabAsset.h"
#include "Asset/Types/TextureAsset.h"
#include "Renderer/MaterialInstance.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Math/Frustum.h"
#include "Renderer/Camera.h"
#include "Renderer/Shader.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/UniformBuffer.h"
#include "entt/entt.h"
#include "tsl/robin_map.h"
#include <glm/glm.hpp>
#include <vector>
#include <array>
#include <memory>
#include <cstdint>
#include <functional>

namespace rv {

struct TerrainCDLODInstance
{
    glm::vec4 offsetScaleLOD; // xy = uvOffset, z = uvScale, w = lodLevel
    glm::vec2 morphConsts;    // x = morphStart, y = 1.0 / (morphEnd - morphStart)
};

struct TerrainQuadNodeBounds
{
    float minNormH = 0.0f;
    float maxNormH = 0.0f;
};

struct CachedTreeInstance
{
    uint32_t prototypeIndex = 0;
    glm::vec3 localBase{ 0.0f };
    glm::mat4 localMatrix{ 1.0f };
    AABB localAABB;
    float groundCeiling = 0.0f;
};

struct TerrainTreeSpatialChunk
{
    AABB localAABB;
    std::vector<CachedTreeInstance> cachedInstances;
};

struct TerrainTreeRenderPart
{
    Ref<MeshAsset> meshAsset;
    std::shared_ptr<GPUMesh> gpuMesh;
    std::shared_ptr<MaterialInstance> materialInstance;
    glm::mat4 localTransform{ 1.0f };
    bool isIdentityTransform = true;
    bool castShadows = true;
};

struct TerrainTreeProtoCache
{
    AssetUUID prefabUUID = AssetUUID::Invalid();
    Ref<PrefabAsset> prefabRef;
    std::vector<TerrainTreeRenderPart> parts;
    AABB combinedLocalAABB;
    bool valid = false;
    bool anyCastShadows = false;
};

struct TerrainGrassDispatchSlot
{
    GLuint indirectBO = 0;
    GLuint instanceSSBO = 0;
    uint32_t maxInstances = 0;
    bool validDispatch = false;
    AssetUUID cachedMeshUUID = AssetUUID::Invalid();
    TerrainTreeProtoCache visuals;
    float meshHeight = 1.0f;
    AssetUUID cachedAlbedoUUID = AssetUUID::Invalid();
    Ref<TextureAsset> albedoTextureAsset;
    AssetUUID cachedMaterialUUID = AssetUUID::Invalid();
};

struct TerrainGPUData
{
    struct SurfaceCache
    {
        GLuint maps[2]{};
        glm::mat4 world{1.0f};
        glm::vec3 dimensions{0.0f};
        glm::vec3 settings{0.0f};
        uint64_t heightRev = 0, splatRev = 0, layerRev = 0;
        int filter = -1;
        int rows = 0;
        int stableFrames = 0;
        uint64_t lastFrame = 0;
        bool hasBaked = false;
    } surface;
    GLuint heightTex = 0;
    GLuint holeTex = 0;
    GLuint splatTex0 = 0;
    GLuint splatTex1 = 0;

    GLuint albedoHeightArray = 0;
    GLuint normalArray = 0;
    GLuint armArray = 0;

    GLuint grassDensityArray = 0;
    uint32_t grassResolution = 0;
    uint32_t grassLayerCount = 0;

    uint32_t heightResolution = 0;
    uint32_t splatResolution = 0;

    uint64_t uploadedHeightRevision = 0;
    uint64_t uploadedHoleRevision = 0;
    uint64_t uploadedSplatRevision = 0;
    uint64_t uploadedLayerRevision = 0;
    uint64_t uploadedGrassRevision = 0;
    uint64_t uploadedTreeRevision = 0;
    uint64_t uploadedTreeSourceRevision = 0;
    uint64_t uploadedTreeHeightRevision = 0;
    bool bakedLayerNearest = false;

    uint32_t leavesPerSide = 1;
    uint32_t maxTreeLOD = 0;
    std::vector<std::vector<TerrainQuadNodeBounds>> quadtreeLevels;

    std::vector<TerrainGrassDispatchSlot> grassSlots;
    std::vector<uint8_t> grassLayerHasDensity;
    std::vector<TerrainTreeSpatialChunk> treeChunks;
    std::vector<TerrainTreeProtoCache> treeProtoCache;

    TerrainGPUData() = default;
    ~TerrainGPUData();
    TerrainGPUData(const TerrainGPUData&) = delete;
    TerrainGPUData& operator=(const TerrainGPUData&) = delete;
    TerrainGPUData(TerrainGPUData&& other) noexcept;
    TerrainGPUData& operator=(TerrainGPUData&& other) noexcept;

    void Destroy();
};

struct TerrainBrushPreview
{
    bool active = false;
    entt::entity targetEntity = entt::null;
    glm::vec3 worldPos{ 0.0f };
    float radius = 5.0f;
    float falloff = 0.5f;
    glm::vec4 color{ 0.15f, 0.75f, 1.0f, 0.85f };
};

struct RenderStats;
class Scene;

class TerrainCache
{
public:
    static constexpr uint32_t PATCH_QUADS = 32;
    static constexpr uint32_t LAYER_ARRAY_RESOLUTION = 1024;
    static constexpr uint32_t LAYER_ARRAY_MIPS = 11;
    static constexpr uint32_t MAX_GRASS_INSTANCES_PER_PROTO = 131072;
    static constexpr int MAX_FOLIAGE_BENDERS = 32;

    static TerrainCache& Get()
    {
        static TerrainCache s_Instance;
        return s_Instance;
    }

    void Init();
    void Shutdown();
    void BeginFrame();

    TerrainGPUData* PrepareTerrain(const Ref<TerrainAsset>& asset);
    void InvalidateAsset(const AssetUUID& uuid);
    void Clear();

    void SelectCDLODNodes(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const glm::mat4& worldMatrix,
        const glm::vec3& lodCameraPos,
        const Frustum* cullFrustum,
        float lodDistanceMultiplier,
        int maxAllowedLODLevels,
        std::vector<TerrainCDLODInstance>& outInstances) const;

    void BindTerrainUniformsAndTextures(
        Shader& shader,
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const TerrainComponent& terrain,
        const glm::vec3& morphCamPos,
        bool bindLayerArrays = true, bool forProps = false) const;

    bool PrepareSurfaceCache(TerrainGPUData& gpu, const TerrainAsset& asset,
        const TransformComponent& transform, const TerrainComponent& terrain) const;
    static void BindSurfaceCache(Shader& shader, const TerrainGPUData& gpu, bool ready);
    static void UnbindTerrainTextures(bool unboundLayerArrays = true);

    void DrawInstancedPatches(const std::vector<TerrainCDLODInstance>& instances);

    void ClearGrassDispatch(TerrainGPUData& gpu);

    void UpdateFoliageInteractors(Scene* scene, const glm::vec3& cameraPos, bool enabled, float recoveryRate);

    void DispatchGrassForCamera(
        TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const TerrainComponent& terrain,
        Camera& camera,
        GLuint hizTexture = 0,
        glm::ivec2 hizSize = glm::ivec2(0),
        int hizMaxMip = 0);

    void RenderGrassGeometry(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TerrainComponent& terrain,
        entt::entity entityID,
        bool needsGBuffer,
        bool overdraw = false);

    void RenderGrassPBR(
        Shader& grassPBRShader,
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const TerrainComponent& terrain,
        const std::function<void(Shader&)>& bindGlobals = {});

    void RenderGrassDirectionalShadow(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TerrainComponent& terrain,
        const glm::mat4& lightSpaceMatrix);

    void RenderTreesGeometry(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const TerrainComponent& terrain,
        Camera& camera,
        entt::entity entityID,
        bool needsGBuffer,
        bool overdraw = false);

    void RenderTreesPBR(
        const std::function<void(Shader&)>& applyGlobals,
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const TerrainComponent& terrain,
        Camera& camera, RenderStats& stats, bool useDepthPrepass);

    void RenderTreesDirectionalOrSpotShadow(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const TerrainComponent& terrain,
        const glm::vec3& lodOrigin,
        const Frustum& lightFrustum,
        const glm::mat4& lightSpaceMatrix,
        bool reverseCull);

    void RenderTreesPointShadow(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const TerrainComponent& terrain,
        const glm::vec3& lightPos,
        const Frustum& faceFrustum,
        const glm::mat4& shadowMatrix,
        int baseLayer,
        int currentFace,
        float farPlane,
        bool reverseCull);

    uint32_t GetPatchIndexCount() const { return m_PatchIndexCount; }

    void SetBrushPreview(const TerrainBrushPreview& preview) { m_BrushPreview = preview; }
    const TerrainBrushPreview& GetBrushPreview() const { return m_BrushPreview; }

private:
    TerrainCache() = default;
    void DrawTreeShadowBatches(Shader& shader, uint32_t instanceBase, bool reverseCull,
        const glm::mat4* lightSpaceMatrix = nullptr);

    struct TreeInstanceGPU
    {
        glm::mat4 model{ 1.0f };
        glm::vec4 fadePad{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

    enum class TreeBlend { Off, Albedo, Full };

    struct TreeDrawBatch
    {
        size_t protoIndex = 0;
        size_t partIndex = 0;
        std::shared_ptr<GPUMesh> mesh;
        std::shared_ptr<MaterialInstance> material;
        uint32_t indexOffset = 0;
        uint32_t indexCount = 0;
        uint32_t instanceOffset = 0;
        uint32_t instanceCount = 0;
        TreeBlend blend = TreeBlend::Off;
    };

    struct TreeBucketMeta
    {
        size_t protoIndex = 0;
        size_t partIndex = 0;
        uint32_t lodIndex = 0;
        bool hasBlend = false;
    };

    struct VisibleTreeRecord
    {
        const CachedTreeInstance* instance = nullptr;
        float normDist = 0.0f;
        float fade = 1.0f;
        float blend = 0.0f;
    };

    void InitSharedGrid();
    void InitLayerPackFBO();
    void InitDefaultGrassMesh();

    void RebuildHeightAndQuadtree(TerrainGPUData& gpu, TerrainAsset& asset, bool fullRebuild);
    void RebuildHoleTexture(TerrainGPUData& gpu, const TerrainAsset& asset, bool fullRecreate);
    void RebuildSplatTextures(TerrainGPUData& gpu, TerrainAsset& asset, bool fullRecreate);
    void BakeLayerTextureArrays(TerrainGPUData& gpu, const TerrainAsset& asset);
    void RebuildGrassDensityTexture(TerrainGPUData& gpu, const TerrainAsset& asset, bool fullRecreate);
    void RebuildTreeSpatialChunks(TerrainGPUData& gpu, const TerrainAsset& asset, bool rebuildProtos, bool forceAll);

    void BuildQuadtreeFull(TerrainGPUData& gpu, const TerrainAsset& asset);
    void UpdateQuadtreeRegion(TerrainGPUData& gpu, const TerrainAsset& asset, const TerrainDirtyRect& rect);

    struct DistantProp
    {
        glm::mat4 model;
        size_t prototype;
        float meshFade, visibility;
    };
    void CollectVisibleTreeBatches(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        const glm::vec3& lodOrigin,
        const Frustum& frustum,
        bool shadowPassOnly,
        std::vector<TreeInstanceGPU>& outInstances,
        std::vector<TreeDrawBatch>& outBatches, std::vector<DistantProp>* distant = nullptr) const;

    bool EnsureCameraTreeBatches(
        const TerrainGPUData& gpu,
        const TerrainAsset& asset,
        const TransformComponent& transform,
        Camera& camera);

    uint32_t UploadTreeInstancesToSSBO(const std::vector<TreeInstanceGPU>& instances);
    void UploadCameraTreeInstancesToSSBO(const std::vector<TreeInstanceGPU>& instances);

    bool m_Initialized = false;
    GLuint m_GridVAO = 0;
    GLuint m_GridVBO = 0;
    GLuint m_GridEBO = 0;
    GLuint m_InstanceVBO = 0;
    size_t m_InstanceVBOCapacity = 0;
    size_t m_InstanceVBOCursor = 0;
    uint32_t m_PatchIndexCount = 0;

    GLuint m_LayerPackFBO = 0;

    std::shared_ptr<GPUMesh> m_DefaultGrassMesh;
    GLuint m_TreeInstanceSSBO = 0;
    size_t m_TreeInstanceSSBOCapacity = 0;
    size_t m_TreeSSBOCursor = 0;
    GLuint m_CameraTreeInstanceSSBO = 0;
    size_t m_CameraTreeInstanceSSBOCapacity = 0;

    tsl::robin_map<AssetUUID, TerrainGPUData> m_Cache;
    uint64_t m_SurfaceFrame = 0;
    TerrainBrushPreview m_BrushPreview;
    float m_FrameWindTime = 0.0f;

    struct alignas(16) GPUFoliageBender
    {
        glm::vec4 posRadius{ 0.0f };
        glm::vec4 dirHeightStr{ 0.0f };
    };

    struct alignas(16) GPUFoliageBendUBO
    {
        int count = 0;
        int pad0 = 0;
        int pad1 = 0;
        int pad2 = 0;
        GPUFoliageBender benders[MAX_FOLIAGE_BENDERS];
    };

    struct FoliageTrailNode
    {
        glm::vec3 feetPos{ 0.0f };
        float radius = 0.8f;
        glm::vec2 dirBias{ 0.0f };
        float height = 1.8f;
        float strength = 0.0f;
    };

    struct FoliageInteractorTrack
    {
        glm::vec3 lastTrailPos{ 0.0f };
        glm::vec3 prevFeetPos{ 0.0f };
        uint64_t seenFrame = 0;
    };

    std::unique_ptr<UniformBuffer> m_FoliageBendUBO;
    const Scene* m_LastFoliageScene = nullptr;
    int m_LastFoliageSceneState = -1;
    tsl::robin_map<uint32_t, FoliageInteractorTrack> m_FoliageTracks;
    std::vector<FoliageTrailNode> m_FoliageTrailNodes;

    mutable std::vector<TreeInstanceGPU> m_ScratchTreeInstances;
    mutable std::vector<TreeDrawBatch> m_ScratchTreeBatches;
    mutable std::vector<size_t> m_ScratchProtoPartOffset;
    mutable std::vector<size_t> m_ScratchPartBaseBucket;
    mutable std::vector<TreeBucketMeta> m_ScratchBucketMeta;
    mutable std::vector<uint32_t> m_ScratchBucketCounts;
    mutable std::vector<uint32_t> m_ScratchBucketWriteCursor;
    mutable std::vector<VisibleTreeRecord> m_ScratchVisibleTrees;

    AssetUUID m_CachedTreeCamTerrainUUID = AssetUUID::Invalid();
    uint64_t m_CachedTreeCamTreeRev = 0;
    uint64_t m_CachedTreeCamHeightRev = 0;
    glm::mat4 m_CachedTreeCamTerrainWorld{ 0.0f };
    glm::mat4 m_CachedTreeCamView{ 0.0f };
    glm::mat4 m_CachedTreeCamProjection{ 1.0f };
    glm::vec3 m_CachedTreeCamPos{ 0.0f };
    std::vector<TreeInstanceGPU> m_CachedTreeCamInstances;
    std::vector<TreeDrawBatch> m_CachedTreeCamBatches;
    std::vector<DistantProp> m_DistantProps;
    uint64_t m_ImpostorRevision = 0;
};

}
