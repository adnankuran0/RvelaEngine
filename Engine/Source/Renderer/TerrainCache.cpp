#include "rvelapch.h"
#include "Renderer/GPUShaderSet.h"
#include "Renderer/GPUResourceManager.h"
#include "Renderer/Texture.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "TerrainCache.h"
#include "Impostors.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TextureAsset.h"
#include "Asset/Types/MeshAsset.h"
#include "Asset/Types/MaterialAsset.h"
#include "Asset/Types/PrefabAsset.h"
#include "Scene/Scene.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/NavMeshAgentComponent.h"
#include "Scene/Components/MaterialComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Core/Time.h"
#include "Core/Log.h"
#include <nlohmann/json.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <algorithm>
#include <map>
#include <tuple>
#include <unordered_map>

namespace rv {

namespace {

struct GLDrawElementsIndirectCommand
{
    uint32_t count = 0;
    uint32_t instanceCount = 0;
    uint32_t firstIndex = 0;
    int32_t  baseVertex = 0;
    uint32_t baseInstance = 0;
};

void DestroyGrassSlots(std::vector<TerrainGrassDispatchSlot>& slots)
{
    for (auto& slot : slots)
    {
        if (slot.indirectBO != 0) { glDeleteBuffers(1, &slot.indirectBO); slot.indirectBO = 0; }
        if (slot.instanceSSBO != 0) { glDeleteBuffers(1, &slot.instanceSSBO); slot.instanceSSBO = 0; }
    }
    slots.clear();
}

void ExpandAABBWithBox(AABB& dst, const AABB& src)
{
    if (!src.IsValid())
        return;
    dst.Expand(src.min);
    dst.Expand(src.max);
}

GLuint ResolveTextureID(bool enabled, const Ref<TextureAsset>& tex)
{
    if (!enabled || !tex || !tex->IsValid())
        return 0;
    return Renderer::GetResourceManager().GetOrUploadTexture(tex).GetID();
}

SamplerDesc MakeTerrainLayerSamplerDesc(TextureFilter filter)
{
    SamplerDesc desc;
    desc.filter = filter;
    desc.repeat = TextureWrap::Repeat;
    desc.aniso = TextureAnisotropy::Default;
    return desc;
}

void AppendTreeRenderPart(
    TerrainTreeProtoCache& cache,
    const AssetUUID& meshUUID,
    std::shared_ptr<MaterialInstance> materialInstance,
    const glm::mat4& localTransform,
    bool castShadows)
{
    if (!meshUUID.IsValid())
        return;
    Ref<MeshAsset> mAsset = AssetManager::Get().GetAsset<MeshAsset>(meshUUID);
    if (!mAsset || !mAsset->IsValid())
        return;
    std::shared_ptr<GPUMesh> gMesh = Renderer::GetResourceManager().GetOrUploadMesh(mAsset);
    if (!gMesh || gMesh->indexCount == 0)
        return;

    TerrainTreeRenderPart part;
    part.meshAsset = std::move(mAsset);
    part.gpuMesh = std::move(gMesh);
    part.materialInstance = std::move(materialInstance);
    part.localTransform = localTransform;
    part.isIdentityTransform = (localTransform == glm::mat4(1.0f));
    part.castShadows = castShadows;

    ExpandAABBWithBox(cache.combinedLocalAABB, part.gpuMesh->localAABB.CalculateWorldAABB(localTransform));
    cache.anyCastShadows |= part.castShadows;
    cache.valid = true;
    cache.parts.push_back(std::move(part));
}

template<typename Prototype>
TerrainTreeProtoCache BuildTerrainVisuals(const Prototype& proto, std::shared_ptr<GPUMesh> fallback = {})
{
    TerrainTreeProtoCache cache;
    cache.prefabUUID = proto.prefabUUID;
    bool loadedFromPrefab = false;

    std::shared_ptr<MaterialInstance> overrideMatInst;
    if (proto.materialUUID.IsValid())
    {
        Ref<MaterialAsset> matAsset = AssetManager::Get().GetAsset<MaterialAsset>(proto.materialUUID);
        if (matAsset)
            overrideMatInst = std::make_shared<MaterialInstance>(MaterialInstance::CreateFromAsset(matAsset));
    }

    if (proto.prefabUUID.IsValid())
    {
        Ref<PrefabAsset> prefab = AssetManager::Get().GetAsset<PrefabAsset>(proto.prefabUUID);
        if (prefab && prefab->IsValid())
        {
            cache.prefabRef = prefab;
            nlohmann::json root = nlohmann::json::parse(prefab->GetJSON(), nullptr, false);
            if (!root.is_discarded() && root.contains("Entities") && root["Entities"].is_array())
            {
                loadedFromPrefab = true;
                const auto& entities = root["Entities"];
                const size_t count = entities.size();

                std::unordered_map<uint64_t, size_t> uuidToIdx;
                uuidToIdx.reserve(count);
                for (size_t i = 0; i < count; ++i)
                {
                    uint64_t id = entities[i].value<uint64_t>("UUID", 0ULL);
                    if (id != 0)
                        uuidToIdx[id] = i;
                }

                std::vector<glm::mat4> worldLocal(count, glm::mat4(1.0f));
                std::vector<bool> worldActive(count, true);
                std::vector<uint8_t> state(count, 0);

                auto solve = [&](auto& self, size_t idx) -> void
                {
                    if (state[idx] == 2)
                        return;
                    if (state[idx] == 1)
                    {
                        state[idx] = 2;
                        return;
                    }
                    state[idx] = 1;

                    const auto& ej = entities[idx];
                    uint64_t parentUUID = ej.value<uint64_t>("ParentUUID", 0ULL);
                    auto pit = (parentUUID != 0) ? uuidToIdx.find(parentUUID) : uuidToIdx.end();
                    bool hasParent = (pit != uuidToIdx.end());

                    TransformComponent tc;
                    if (ej.contains("Transform") && ej["Transform"].is_object())
                        tc.Deserialize(ej["Transform"]);
                    if (!hasParent)
                        tc.SetPosition(glm::vec3(0.0f));

                    bool selfActive = ej.value("IsActive", true);
                    if (hasParent)
                    {
                        size_t pIdx = pit->second;
                        self(self, pIdx);
                        worldActive[idx] = selfActive && worldActive[pIdx];
                        worldLocal[idx] = worldLocal[pIdx] * tc.GetLocalMatrix();
                    }
                    else
                    {
                        worldActive[idx] = selfActive;
                        worldLocal[idx] = tc.GetLocalMatrix();
                    }
                    state[idx] = 2;
                };

                for (size_t i = 0; i < count; ++i)
                    solve(solve, i);

                for (size_t i = 0; i < count; ++i)
                {
                    if (!worldActive[i])
                        continue;
                    const auto& ej = entities[i];
                    if (!ej.contains("Mesh") || !ej["Mesh"].is_object())
                        continue;
                    const auto& mj = ej["Mesh"];
                    if (!mj.contains("mesh") || !mj["mesh"].is_string())
                        continue;

                    AssetUUID partMeshUUID = AssetUUID::FromString(mj["mesh"].get<std::string>());
                    std::shared_ptr<MaterialInstance> partMatInst = overrideMatInst;
                    if (!partMatInst && ej.contains("Material") && ej["Material"].is_object())
                    {
                        MaterialComponent mc;
                        mc.Deserialize(ej["Material"]);
                        if (!mc.GetInstance().IsDefault() || mc.GetInstance().HasAnyOverride())
                            partMatInst = std::make_shared<MaterialInstance>(mc.GetInstance());
                    }

                    bool partCastShadows = true;
                    if (ej.contains("MeshRendererComponent") && ej["MeshRendererComponent"].is_object())
                    {
                        MeshRendererComponent mrc;
                        mrc.Deserialize(ej["MeshRendererComponent"]);
                        partCastShadows = mrc.IsCastShadow();
                    }
                    else if (ej.contains("MeshRenderer") && ej["MeshRenderer"].is_object())
                    {
                        MeshRendererComponent mrc;
                        mrc.Deserialize(ej["MeshRenderer"]);
                        partCastShadows = mrc.IsCastShadow();
                    }

                    AppendTreeRenderPart(cache, partMeshUUID, std::move(partMatInst), worldLocal[i], partCastShadows);
                }
            }
        }
    }

    if (!loadedFromPrefab && proto.meshUUID.IsValid())
        AppendTreeRenderPart(cache, proto.meshUUID, overrideMatInst, glm::mat4(1.0f), true);

    if (!cache.valid && !cache.prefabRef && fallback)
    {
        auto& part = cache.parts.emplace_back();
        part.gpuMesh = std::move(fallback);
        part.materialInstance = overrideMatInst;
    }
    return cache;
}

} // namespace

TerrainGPUData::~TerrainGPUData()
{
    Destroy();
}

TerrainGPUData::TerrainGPUData(TerrainGPUData&& other) noexcept
{
    *this = std::move(other);
}

TerrainGPUData& TerrainGPUData::operator=(TerrainGPUData&& other) noexcept
{
    if (this == &other)
        return *this;

    Destroy();

    heightTex = other.heightTex; other.heightTex = 0;
    surface = other.surface;
    other.surface = {};
    holeTex = other.holeTex; other.holeTex = 0;
    splatTex0 = other.splatTex0; other.splatTex0 = 0;
    splatTex1 = other.splatTex1; other.splatTex1 = 0;
    albedoHeightArray = other.albedoHeightArray; other.albedoHeightArray = 0;
    normalArray = other.normalArray; other.normalArray = 0;
    armArray = other.armArray; other.armArray = 0;
    grassDensityArray = other.grassDensityArray; other.grassDensityArray = 0;

    grassResolution = other.grassResolution;
    grassLayerCount = other.grassLayerCount;
    heightResolution = other.heightResolution;
    splatResolution = other.splatResolution;
    uploadedHeightRevision = other.uploadedHeightRevision;
    uploadedHoleRevision = other.uploadedHoleRevision;
    uploadedSplatRevision = other.uploadedSplatRevision;
    uploadedLayerRevision = other.uploadedLayerRevision;
    uploadedGrassRevision = other.uploadedGrassRevision;
    uploadedTreeRevision = other.uploadedTreeRevision;
    uploadedTreeSourceRevision = other.uploadedTreeSourceRevision;
    uploadedTreeHeightRevision = other.uploadedTreeHeightRevision;
    bakedLayerNearest = other.bakedLayerNearest;
    leavesPerSide = other.leavesPerSide;
    maxTreeLOD = other.maxTreeLOD;
    quadtreeLevels = std::move(other.quadtreeLevels);
    grassSlots = std::move(other.grassSlots);
    grassLayerHasDensity = std::move(other.grassLayerHasDensity);
    treeChunks = std::move(other.treeChunks);
    treeProtoCache = std::move(other.treeProtoCache);
    return *this;
}

void TerrainGPUData::Destroy()
{
    if (heightTex != 0) { glDeleteTextures(1, &heightTex); heightTex = 0; }
    if (surface.maps[0]) glDeleteTextures(2, surface.maps);
    surface = {};
    if (holeTex != 0) { glDeleteTextures(1, &holeTex); holeTex = 0; }
    if (splatTex0 != 0) { glDeleteTextures(1, &splatTex0); splatTex0 = 0; }
    if (splatTex1 != 0) { glDeleteTextures(1, &splatTex1); splatTex1 = 0; }
    if (albedoHeightArray != 0) { glDeleteTextures(1, &albedoHeightArray); albedoHeightArray = 0; }
    if (normalArray != 0) { glDeleteTextures(1, &normalArray); normalArray = 0; }
    if (armArray != 0) { glDeleteTextures(1, &armArray); armArray = 0; }
    if (grassDensityArray != 0) { glDeleteTextures(1, &grassDensityArray); grassDensityArray = 0; }
    DestroyGrassSlots(grassSlots);
    grassLayerHasDensity.clear();
    treeChunks.clear();
    treeProtoCache.clear();
}

void TerrainCache::Init()
{
    if (m_Initialized)
        return;

    InitSharedGrid();
    InitLayerPackFBO();
    InitDefaultGrassMesh();
    GPUFoliageBendUBO emptyBendUBO{};
    m_FoliageBendUBO = std::make_unique<UniformBuffer>(sizeof(GPUFoliageBendUBO), 5);
    m_FoliageBendUBO->SetData(0, sizeof(GPUFoliageBendUBO), &emptyBendUBO);
    m_Initialized = true;
}

void TerrainCache::BeginFrame()
{
    ++m_SurfaceFrame;
    m_TreeSSBOCursor = 0;
    m_InstanceVBOCursor = 0;
}

void TerrainCache::Shutdown()
{
    Clear();

    m_FoliageBendUBO.reset();
    m_FoliageTracks.clear();
    m_FoliageTrailNodes.clear();
    m_LastFoliageScene = nullptr;
    m_LastFoliageSceneState = -1;

    m_DefaultGrassMesh.reset();
    if (m_TreeInstanceSSBO != 0) { glDeleteBuffers(1, &m_TreeInstanceSSBO); m_TreeInstanceSSBO = 0; }
    m_TreeInstanceSSBOCapacity = 0;
    m_TreeSSBOCursor = 0;
    if (m_CameraTreeInstanceSSBO != 0) { glDeleteBuffers(1, &m_CameraTreeInstanceSSBO); m_CameraTreeInstanceSSBO = 0; }
    m_CameraTreeInstanceSSBOCapacity = 0;

    if (m_LayerPackFBO != 0) { glDeleteFramebuffers(1, &m_LayerPackFBO); m_LayerPackFBO = 0; }
    if (m_InstanceVBO != 0) { glDeleteBuffers(1, &m_InstanceVBO); m_InstanceVBO = 0; }
    if (m_GridEBO != 0) { glDeleteBuffers(1, &m_GridEBO); m_GridEBO = 0; }
    if (m_GridVBO != 0) { glDeleteBuffers(1, &m_GridVBO); m_GridVBO = 0; }
    if (m_GridVAO != 0) { glDeleteVertexArrays(1, &m_GridVAO); m_GridVAO = 0; }

    m_InstanceVBOCapacity = 0;
    m_InstanceVBOCursor = 0;
    m_PatchIndexCount = 0;
    m_Initialized = false;
}

void TerrainCache::InvalidateAsset(const AssetUUID& uuid)
{
    m_Cache.erase(uuid);

    for (auto it = m_Cache.begin(); it != m_Cache.end(); ++it)
    {
        auto& protos = it.value().treeProtoCache;
        const auto referencesAsset = [&uuid](const TerrainTreeProtoCache& proto) {
            if (proto.prefabUUID == uuid) return true;
            const auto matches = [&](const Ref<TextureAsset>& t) { return t && t->GetUUID() == uuid; };
            for (const auto& part : proto.parts)
            {
                const auto& m = part.materialInstance;
                if ((part.meshAsset && part.meshAsset->GetUUID() == uuid) || (m && (m->GetSourceUUID() == uuid ||
                    matches(m->GetAlbedoTexture()) || matches(m->GetNormalTexture()) || matches(m->GetAOTexture()) ||
                    matches(m->GetRoughnessTex()) || matches(m->GetMetallicTexture()) || matches(m->GetARMTexture()))))
                    return true;
            }
            return false;
        };
        for (auto& slot : it.value().grassSlots)
        {
            if (referencesAsset(slot.visuals) || slot.cachedMeshUUID == uuid ||
                slot.cachedMaterialUUID == uuid || slot.cachedAlbedoUUID == uuid)
            {
                slot.visuals = {};
                slot.validDispatch = false;
                slot.cachedAlbedoUUID = AssetUUID::Invalid();
                slot.albedoTextureAsset.Reset();
            }
        }
        if (std::any_of(protos.begin(), protos.end(), referencesAsset))
            protos.clear();
    }

    if (m_CachedTreeCamTerrainUUID == uuid)
    {
        m_CachedTreeCamTerrainUUID = AssetUUID::Invalid();
        m_CachedTreeCamInstances.clear();
        m_CachedTreeCamBatches.clear();
    }
}

void TerrainCache::Clear()
{
    Impostors::Clear();
    m_Cache.clear();
    m_FoliageTracks.clear();
    m_FoliageTrailNodes.clear();
    m_LastFoliageScene = nullptr;
    m_LastFoliageSceneState = -1;
    m_CachedTreeCamTerrainUUID = AssetUUID::Invalid();
    m_CachedTreeCamInstances.clear();
    m_CachedTreeCamBatches.clear();
    m_ScratchTreeInstances.clear();
    m_ScratchTreeBatches.clear();
    m_ScratchProtoPartOffset.clear();
    m_ScratchPartBaseBucket.clear();
    m_ScratchBucketMeta.clear();
    m_ScratchBucketCounts.clear();
    m_ScratchBucketWriteCursor.clear();
    m_ScratchVisibleTrees.clear();
}

void TerrainCache::InitSharedGrid()
{
    const uint32_t vertsPerSide = PATCH_QUADS + 1;
    std::vector<glm::vec3> vertices;
    vertices.reserve(static_cast<size_t>(vertsPerSide) * vertsPerSide + static_cast<size_t>(vertsPerSide) * 4);

    for (uint32_t z = 0; z < vertsPerSide; ++z)
    {
        for (uint32_t x = 0; x < vertsPerSide; ++x)
        {
            vertices.emplace_back(static_cast<float>(x), static_cast<float>(z), 0.0f);
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(static_cast<size_t>(PATCH_QUADS) * PATCH_QUADS * 6 + static_cast<size_t>(PATCH_QUADS) * 24);

    for (uint32_t z = 0; z < PATCH_QUADS; ++z)
    {
        for (uint32_t x = 0; x < PATCH_QUADS; ++x)
        {
            uint32_t v00 = z * vertsPerSide + x;
            uint32_t v10 = v00 + 1;
            uint32_t v01 = (z + 1) * vertsPerSide + x;
            uint32_t v11 = v01 + 1;

            indices.push_back(v00);
            indices.push_back(v01);
            indices.push_back(v10);

            indices.push_back(v10);
            indices.push_back(v01);
            indices.push_back(v11);
        }
    }

    // Border skirts prevent T-junction pinhole cracks across CDLOD seams and steep slopes.
    auto appendSkirtStrip = [&](uint32_t stepCount, auto getSurfaceIdx, auto makeSkirtPos, bool flipWinding) {
        const uint32_t skirtBase = static_cast<uint32_t>(vertices.size());
        for (uint32_t i = 0; i <= stepCount; ++i)
            vertices.push_back(makeSkirtPos(i));

        for (uint32_t i = 0; i < stepCount; ++i)
        {
            uint32_t s0 = getSurfaceIdx(i);
            uint32_t s1 = getSurfaceIdx(i + 1);
            uint32_t k0 = skirtBase + i;
            uint32_t k1 = skirtBase + i + 1;

            if (!flipWinding)
            {
                indices.push_back(s0);
                indices.push_back(s1);
                indices.push_back(k0);

                indices.push_back(s1);
                indices.push_back(k1);
                indices.push_back(k0);
            }
            else
            {
                indices.push_back(s0);
                indices.push_back(k0);
                indices.push_back(s1);

                indices.push_back(s1);
                indices.push_back(k0);
                indices.push_back(k1);
            }
        }
    };

    appendSkirtStrip(
        PATCH_QUADS,
        [](uint32_t x) { return x; },
        [](uint32_t x) { return glm::vec3(static_cast<float>(x), 0.0f, 1.0f); },
        false
    );
    appendSkirtStrip(
        PATCH_QUADS,
        [vertsPerSide](uint32_t x) { return PATCH_QUADS * vertsPerSide + x; },
        [](uint32_t x) { return glm::vec3(static_cast<float>(x), static_cast<float>(PATCH_QUADS), 1.0f); },
        true
    );
    appendSkirtStrip(
        PATCH_QUADS,
        [vertsPerSide](uint32_t z) { return z * vertsPerSide; },
        [](uint32_t z) { return glm::vec3(0.0f, static_cast<float>(z), 1.0f); },
        true
    );
    appendSkirtStrip(
        PATCH_QUADS,
        [vertsPerSide](uint32_t z) { return z * vertsPerSide + PATCH_QUADS; },
        [](uint32_t z) { return glm::vec3(static_cast<float>(PATCH_QUADS), static_cast<float>(z), 1.0f); },
        false
    );

    m_PatchIndexCount = static_cast<uint32_t>(indices.size());

    glGenVertexArrays(1, &m_GridVAO);
    glGenBuffers(1, &m_GridVBO);
    glGenBuffers(1, &m_GridEBO);
    glGenBuffers(1, &m_InstanceVBO);

    glBindVertexArray(m_GridVAO);

    glBindBuffer(GL_ARRAY_BUFFER, m_GridVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(glm::vec3)), vertices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (const void*)0);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_GridEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)), indices.data(), GL_STATIC_DRAW);

    m_InstanceVBOCapacity = 512;
    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_InstanceVBOCapacity * sizeof(TerrainCDLODInstance)), nullptr, GL_STREAM_DRAW);

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(TerrainCDLODInstance), (const void*)offsetof(TerrainCDLODInstance, offsetScaleLOD));
    glVertexAttribDivisor(1, 1);

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(TerrainCDLODInstance), (const void*)offsetof(TerrainCDLODInstance, morphConsts));
    glVertexAttribDivisor(2, 1);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void TerrainCache::InitLayerPackFBO()
{
    glGenFramebuffers(1, &m_LayerPackFBO);
}

void TerrainCache::InitDefaultGrassMesh()
{
    m_DefaultGrassMesh = std::make_shared<GPUMesh>();

    std::vector<Vertex> verts;
    std::vector<unsigned int> indices;

    constexpr int planeCount = 3;
    constexpr float halfW = 0.22f;
    constexpr float midHalfW = 0.14f;

    for (int p = 0; p < planeCount; ++p)
    {
        float angle = static_cast<float>(p) * (3.14159265f / static_cast<float>(planeCount));
        glm::vec3 right(std::cos(angle), 0.0f, std::sin(angle));
        glm::vec3 normal(-std::sin(angle), 0.35f, std::cos(angle));
        normal = glm::normalize(normal);
        glm::vec3 bendDir(-std::sin(angle), 0.0f, std::cos(angle));

        unsigned int base = static_cast<unsigned int>(verts.size());

        verts.push_back({ -right * halfW, normal, right, { 0.0f, 0.0f } });
        verts.push_back({  right * halfW, normal, right, { 1.0f, 0.0f } });
        verts.push_back({ -right * midHalfW + glm::vec3(0.0f, 0.52f, 0.0f) + bendDir * 0.04f, normal, right, { 0.15f, 0.52f } });
        verts.push_back({  right * midHalfW + glm::vec3(0.0f, 0.52f, 0.0f) + bendDir * 0.04f, normal, right, { 0.85f, 0.52f } });
        verts.push_back({  glm::vec3(0.0f, 1.0f, 0.0f) + bendDir * 0.12f, glm::normalize(normal + glm::vec3(0.0f, 0.6f, 0.0f)), right, { 0.5f, 1.0f } });

        indices.push_back(base + 0);
        indices.push_back(base + 1);
        indices.push_back(base + 2);

        indices.push_back(base + 1);
        indices.push_back(base + 3);
        indices.push_back(base + 2);

        indices.push_back(base + 2);
        indices.push_back(base + 3);
        indices.push_back(base + 4);
    }

    std::vector<float> packed;
    PackVertices(verts, packed);

    m_DefaultGrassMesh->indexCount = static_cast<unsigned int>(indices.size());
    m_DefaultGrassMesh->localAABB = AABB(glm::vec3(-0.35f, 0.0f, -0.35f), glm::vec3(0.35f, 1.0f, 0.35f));
    m_DefaultGrassMesh->lods.push_back({ 0, m_DefaultGrassMesh->indexCount, 0.5f, 0.0f });

    m_DefaultGrassMesh->VAO.Init();
    m_DefaultGrassMesh->VAO.Bind();

    m_DefaultGrassMesh->VBO.Init(packed.data(), packed.size() * sizeof(float));
    m_DefaultGrassMesh->VBO.Bind();

    m_DefaultGrassMesh->layout = BufferLayout();
    m_DefaultGrassMesh->layout.BindVertexBuffer(m_DefaultGrassMesh->VBO.getID());
    m_DefaultGrassMesh->layout.Push<float>(3);
    m_DefaultGrassMesh->layout.Push<float>(3);
    m_DefaultGrassMesh->layout.Push<float>(3);
    m_DefaultGrassMesh->layout.Push<float>(2);
    m_DefaultGrassMesh->VAO.SetBufferLayout(m_DefaultGrassMesh->layout);

    m_DefaultGrassMesh->EBO.Init(indices.data(), indices.size() * sizeof(unsigned int));
    m_DefaultGrassMesh->EBO.Bind();
    m_DefaultGrassMesh->VAO.Unbind();
}

TerrainGPUData* TerrainCache::PrepareTerrain(const Ref<TerrainAsset>& asset)
{
    if (!asset || !asset->IsValid())
        return nullptr;

    if (!m_Initialized)
        Init();

    const AssetUUID uuid = asset->GetUUID();
    auto it = m_Cache.find(uuid);
    bool isNew = false;
    if (it == m_Cache.end())
    {
        it = m_Cache.emplace(uuid, TerrainGPUData{}).first;
        isNew = true;
    }

    TerrainGPUData& gpu = it.value();

    bool heightResChanged = (gpu.heightResolution != asset->GetHeightResolution());
    bool splatResChanged = (gpu.splatResolution != asset->GetSplatResolution());
    bool grassResChanged = (gpu.grassResolution != asset->GetGrassResolution()) ||
                           (gpu.grassLayerCount != std::max<uint32_t>(1u, static_cast<uint32_t>(asset->GetGrassPrototypes().size())));

    if (isNew || heightResChanged || gpu.uploadedHeightRevision != asset->GetHeightRevision())
    {
        RebuildHeightAndQuadtree(gpu, *asset, isNew || heightResChanged || gpu.heightTex == 0);
        gpu.uploadedHeightRevision = asset->GetHeightRevision();
    }

    const bool holesChanged = isNew || heightResChanged || gpu.uploadedHoleRevision != asset->GetHoleRevision();
    if (holesChanged)
    {
        RebuildHoleTexture(gpu, *asset, isNew || heightResChanged || gpu.holeTex == 0);
        gpu.uploadedHoleRevision = asset->GetHoleRevision();
    }

    if (isNew || splatResChanged || gpu.uploadedSplatRevision != asset->GetSplatRevision())
    {
        RebuildSplatTextures(gpu, *asset, isNew || splatResChanged || gpu.splatTex0 == 0 || gpu.splatTex1 == 0);
        gpu.uploadedSplatRevision = asset->GetSplatRevision();
    }

    const bool wantNearestBake = (MakeTerrainLayerSamplerDesc(asset->GetLayerTextureFilter()).Resolve().magFilter == MagFilter::NEAREST);
    if (isNew || gpu.albedoHeightArray == 0 || gpu.uploadedLayerRevision != asset->GetLayerRevision() || gpu.bakedLayerNearest != wantNearestBake)
    {
        BakeLayerTextureArrays(gpu, *asset);
        gpu.uploadedLayerRevision = asset->GetLayerRevision();
        gpu.bakedLayerNearest = wantNearestBake;
    }

    if (isNew || grassResChanged || gpu.uploadedGrassRevision != asset->GetGrassRevision())
    {
        RebuildGrassDensityTexture(gpu, *asset, isNew || grassResChanged || gpu.grassDensityArray == 0);
        gpu.uploadedGrassRevision = asset->GetGrassRevision();
    }

    const bool treeProtosDirty = isNew || gpu.uploadedTreeSourceRevision != asset->GetTreeSourceRevision() ||
                                 gpu.treeProtoCache.size() != asset->GetTreePrototypes().size();
    const bool treeSurfaceDirty = holesChanged || gpu.uploadedTreeHeightRevision != asset->GetHeightRevision();
    if (treeProtosDirty || treeSurfaceDirty || gpu.uploadedTreeRevision != asset->GetTreeRevision())
    {
        RebuildTreeSpatialChunks(gpu, *asset, treeProtosDirty, treeSurfaceDirty || treeProtosDirty);
        gpu.uploadedTreeSourceRevision = asset->GetTreeSourceRevision();
        gpu.uploadedTreeRevision = asset->GetTreeRevision();
        gpu.uploadedTreeHeightRevision = asset->GetHeightRevision();

        if (m_CachedTreeCamTerrainUUID == uuid)
        {
            m_CachedTreeCamTerrainUUID = AssetUUID::Invalid();
            m_CachedTreeCamInstances.clear();
            m_CachedTreeCamBatches.clear();
        }
    }

    gpu.heightResolution = asset->GetHeightResolution();
    gpu.splatResolution = asset->GetSplatResolution();

    return &gpu;
}

void TerrainCache::RebuildHeightAndQuadtree(TerrainGPUData& gpu, TerrainAsset& asset, bool fullRebuild)
{
    const uint32_t res = asset.GetHeightResolution();
    const auto& heights = asset.GetHeights();

    if (fullRebuild)
    {
        if (gpu.heightTex == 0)
            glGenTextures(1, &gpu.heightTex);

        glBindTexture(GL_TEXTURE_2D, gpu.heightTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, static_cast<GLsizei>(res), static_cast<GLsizei>(res), 0, GL_RED, GL_FLOAT, heights.data());
        glBindTexture(GL_TEXTURE_2D, 0);

        BuildQuadtreeFull(gpu, asset);
        asset.ClearRenderHeightDirtyRect();
        return;
    }

    const TerrainDirtyRect& dirty = asset.GetRenderHeightDirtyRect();
    if (!dirty.valid)
    {
        glBindTexture(GL_TEXTURE_2D, gpu.heightTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(res), static_cast<GLsizei>(res), GL_RED, GL_FLOAT, heights.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        BuildQuadtreeFull(gpu, asset);
        return;
    }

    uint32_t x0 = std::min(dirty.minX, res - 1);
    uint32_t z0 = std::min(dirty.minZ, res - 1);
    uint32_t x1 = std::min(dirty.maxX, res - 1);
    uint32_t z1 = std::min(dirty.maxZ, res - 1);
    uint32_t subW = (x1 - x0) + 1;
    uint32_t subH = (z1 - z0) + 1;

    glBindTexture(GL_TEXTURE_2D, gpu.heightTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(res));
    const float* subPtr = heights.data() + static_cast<size_t>(z0) * res + x0;
    glTexSubImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(x0), static_cast<GLint>(z0), static_cast<GLsizei>(subW), static_cast<GLsizei>(subH), GL_RED, GL_FLOAT, subPtr);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    UpdateQuadtreeRegion(gpu, asset, dirty);
    asset.ClearRenderHeightDirtyRect();
}

void TerrainCache::RebuildHoleTexture(TerrainGPUData& gpu, const TerrainAsset& asset, bool fullRecreate)
{
    const uint32_t quads = asset.GetQuadCountPerSide();
    if (quads == 0)
        return;

    const auto& holes = asset.GetHoleMask();
    std::vector<uint8_t> normalizedMask(holes.size(), 0u);
    for (size_t i = 0; i < holes.size(); ++i)
        normalizedMask[i] = holes[i] ? 255u : 0u;

    if (fullRecreate || gpu.holeTex == 0)
    {
        if (gpu.holeTex == 0)
            glGenTextures(1, &gpu.holeTex);

        glBindTexture(GL_TEXTURE_2D, gpu.holeTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, static_cast<GLsizei>(quads), static_cast<GLsizei>(quads), 0, GL_RED, GL_UNSIGNED_BYTE, normalizedMask.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, gpu.holeTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(quads), static_cast<GLsizei>(quads), GL_RED, GL_UNSIGNED_BYTE, normalizedMask.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void TerrainCache::RebuildSplatTextures(TerrainGPUData& gpu, TerrainAsset& asset, bool fullRecreate)
{
    const uint32_t res = asset.GetSplatResolution();
    if (res == 0)
        return;

    auto initOrUpdateOne = [&](GLuint& tex, const std::vector<uint8_t>& data, const TerrainDirtyRect& dirty, bool recreate) {
        if (recreate || tex == 0)
        {
            if (tex == 0)
                glGenTextures(1, &tex);

            glBindTexture(GL_TEXTURE_2D, tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(res), static_cast<GLsizei>(res), 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            return;
        }

        glBindTexture(GL_TEXTURE_2D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        if (dirty.valid)
        {
            uint32_t x0 = std::min(dirty.minX, res - 1);
            uint32_t z0 = std::min(dirty.minZ, res - 1);
            uint32_t x1 = std::min(dirty.maxX, res - 1);
            uint32_t z1 = std::min(dirty.maxZ, res - 1);
            uint32_t subW = (x1 - x0) + 1;
            uint32_t subH = (z1 - z0) + 1;

            glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(res));
            const uint8_t* subPtr = data.data() + (static_cast<size_t>(z0) * res + x0) * 4;
            glTexSubImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(x0), static_cast<GLint>(z0), static_cast<GLsizei>(subW), static_cast<GLsizei>(subH), GL_RGBA, GL_UNSIGNED_BYTE, subPtr);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        }
        else
        {
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(res), static_cast<GLsizei>(res), GL_RGBA, GL_UNSIGNED_BYTE, data.data());
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    };

    const TerrainDirtyRect& dirty = asset.GetRenderSplatDirtyRect();
    initOrUpdateOne(gpu.splatTex0, asset.GetSplatMap(0), dirty, fullRecreate);
    initOrUpdateOne(gpu.splatTex1, asset.GetSplatMap(1), dirty, fullRecreate);
    asset.ClearRenderSplatDirtyRect();
}

void TerrainCache::BakeLayerTextureArrays(TerrainGPUData& gpu, const TerrainAsset& asset)
{
    auto ensureArrayTex = [](GLuint& tex, GLenum internalFormat) {
        if (tex != 0)
            return;

        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
        glTexStorage3D(
            GL_TEXTURE_2D_ARRAY,
            static_cast<GLsizei>(LAYER_ARRAY_MIPS),
            internalFormat,
            static_cast<GLsizei>(LAYER_ARRAY_RESOLUTION),
            static_cast<GLsizei>(LAYER_ARRAY_RESOLUTION),
            static_cast<GLsizei>(MAX_TERRAIN_LAYERS)
        );
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        float maxAniso = 8.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY, std::min(maxAniso, 16.0f));
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    };

    ensureArrayTex(gpu.albedoHeightArray, GL_SRGB8_ALPHA8);
    ensureArrayTex(gpu.normalArray, GL_RG8);
    ensureArrayTex(gpu.armArray, GL_RGBA8);

    GLint prevFBO = 0;
    GLint prevViewport[4] = { 0, 0, 1, 1 };
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    GLboolean wasDepthTest = glIsEnabled(GL_DEPTH_TEST);
    GLboolean wasCullFace = glIsEnabled(GL_CULL_FACE);
    GLboolean wasBlend = glIsEnabled(GL_BLEND);
    GLboolean wasSRGB = glIsEnabled(GL_FRAMEBUFFER_SRGB);

    glBindFramebuffer(GL_FRAMEBUFFER, m_LayerPackFBO);
    glViewport(0, 0, static_cast<GLsizei>(LAYER_ARRAY_RESOLUTION), static_cast<GLsizei>(LAYER_ARRAY_RESOLUTION));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_FRAMEBUFFER_SRGB);

    GLenum drawBufs[3] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2 };
    glDrawBuffers(3, drawBufs);

    Shader& packShader = ShaderManager::Get("TerrainLayerPack");
    packShader.use();
    packShader.setInt("u_SrcAlbedo", 0);
    packShader.setInt("u_SrcNormal", 1);
    packShader.setInt("u_SrcARM", 2);
    packShader.setInt("u_SrcRoughness", 3);
    packShader.setInt("u_SrcMetallic", 4);
    packShader.setInt("u_SrcHeight", 5);

    const bool wantNearestBake = (MakeTerrainLayerSamplerDesc(asset.GetLayerTextureFilter()).Resolve().magFilter == MagFilter::NEAREST);
    GLuint bakeSamplerID = 0;
    if (wantNearestBake)
    {
        SamplerDesc bakeDesc;
        bakeDesc.filter = TextureFilter::Nearest;
        bakeDesc.repeat = TextureWrap::Repeat;
        bakeDesc.aniso = TextureAnisotropy::Off;
        bakeSamplerID = Sampler(bakeDesc).GetID();
    }
    for (int slot = 0; slot < 6; ++slot)
        glBindSampler(slot, bakeSamplerID);

    auto resolveOptionalTexID = [](const AssetUUID& uuid) -> GLuint {
        if (!uuid.IsValid())
            return 0;
        auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(uuid);
        if (!texAsset || !texAsset->IsValid())
            return 0;
        return Renderer::GetResourceManager().GetOrUploadTexture(texAsset).GetID();
    };

    const auto& layers = asset.GetLayers();
    for (int i = 0; i < static_cast<int>(MAX_TERRAIN_LAYERS); ++i)
    {
        const TerrainLayer& layer = layers[i];
        const GLuint albedoID = resolveOptionalTexID(layer.albedoTextureUUID);
        const GLuint normalID = resolveOptionalTexID(layer.normalTextureUUID);
        const GLuint armID    = resolveOptionalTexID(layer.armTextureUUID);
        const GLuint roughID  = resolveOptionalTexID(layer.roughnessTextureUUID);
        const GLuint metalID  = resolveOptionalTexID(layer.metallicTextureUUID);
        const GLuint heightID = resolveOptionalTexID(layer.heightTextureUUID);

        glBindTextureUnit(0, albedoID);
        glBindTextureUnit(1, normalID);
        glBindTextureUnit(2, armID);
        glBindTextureUnit(3, roughID);
        glBindTextureUnit(4, metalID);
        glBindTextureUnit(5, heightID);

        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, gpu.albedoHeightArray, 0, i);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, gpu.normalArray, 0, i);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, gpu.armArray, 0, i);

        packShader.setBool("u_HasAlbedo", albedoID != 0);
        packShader.setBool("u_HasNormal", normalID != 0);
        packShader.setBool("u_HasARM", armID != 0);
        packShader.setBool("u_HasRoughness", roughID != 0);
        packShader.setBool("u_HasMetallic", metalID != 0);
        packShader.setBool("u_HasHeight", heightID != 0);

        Renderer::DrawFullScreenQuad();
    }

    for (int slot = 0; slot < 6; ++slot)
    {
        glBindTextureUnit(slot, 0);
        glBindSampler(slot, 0);
    }

    glFramebufferTexture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, 0, 0);
    glFramebufferTexture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, 0, 0);
    glFramebufferTexture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, 0, 0);

    glGenerateTextureMipmap(gpu.albedoHeightArray);
    glGenerateTextureMipmap(gpu.normalArray);
    glGenerateTextureMipmap(gpu.armArray);

    if (wasDepthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (wasCullFace) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (wasBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (wasSRGB) glEnable(GL_FRAMEBUFFER_SRGB); else glDisable(GL_FRAMEBUFFER_SRGB);

    glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
}

void TerrainCache::RebuildGrassDensityTexture(TerrainGPUData& gpu, const TerrainAsset& asset, bool fullRecreate)
{
    const uint32_t res = asset.GetGrassResolution();
    const uint32_t protoCount = static_cast<uint32_t>(asset.GetGrassPrototypes().size());
    const uint32_t layers = std::max(1u, protoCount);

    if (fullRecreate || gpu.grassDensityArray == 0 || gpu.grassResolution != res || gpu.grassLayerCount != layers)
    {
        if (gpu.grassDensityArray != 0)
        {
            glDeleteTextures(1, &gpu.grassDensityArray);
            gpu.grassDensityArray = 0;
        }

        glGenTextures(1, &gpu.grassDensityArray);
        glBindTexture(GL_TEXTURE_2D_ARRAY, gpu.grassDensityArray);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_R8, static_cast<GLsizei>(res), static_cast<GLsizei>(res), static_cast<GLsizei>(layers));
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        gpu.grassResolution = res;
        gpu.grassLayerCount = layers;
    }

    glBindTexture(GL_TEXTURE_2D_ARRAY, gpu.grassDensityArray);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    gpu.grassLayerHasDensity.assign(layers, 0u);
    std::vector<uint8_t> zeroSlice;
    for (uint32_t i = 0; i < layers; ++i)
    {
        if (i < protoCount && asset.GetGrassDensityMap(i).size() == static_cast<size_t>(res) * res)
        {
            const auto& density = asset.GetGrassDensityMap(i);
            gpu.grassLayerHasDensity[i] = std::any_of(density.begin(), density.end(), [](uint8_t v) { return v > 0; }) ? 1u : 0u;
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, static_cast<GLint>(i), static_cast<GLsizei>(res), static_cast<GLsizei>(res), 1, GL_RED, GL_UNSIGNED_BYTE, density.data());
        }
        else
        {
            if (zeroSlice.empty())
                zeroSlice.assign(static_cast<size_t>(res) * res, 0u);
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, static_cast<GLint>(i), static_cast<GLsizei>(res), static_cast<GLsizei>(res), 1, GL_RED, GL_UNSIGNED_BYTE, zeroSlice.data());
        }
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

static float TreeGroundCeiling(const TerrainGPUData& gpu, const TerrainAsset& asset, const AABB& bounds)
{
    if (!bounds.IsValid() || gpu.quadtreeLevels.empty())
        return asset.GetMaxHeight();
    const auto lo = glm::clamp(asset.LocalXZToUV(bounds.min.x, bounds.min.z), glm::vec2(0), glm::vec2(1));
    const auto hi = glm::clamp(asset.LocalXZToUV(bounds.max.x, bounds.max.z), glm::vec2(0), glm::vec2(1));
    uint32_t level = 0, side = gpu.leavesPerSide;
    while (level < gpu.maxTreeLOD && std::max(hi.x - lo.x, hi.y - lo.y) * side > 1.0f)
    {
        ++level;
        side >>= 1;
    }
    auto cell = [side](float v) { return std::min(side - 1, static_cast<uint32_t>(v * side)); };
    float highest = 0.0f;
    for (uint32_t z = cell(lo.y); z <= cell(hi.y); ++z)
        for (uint32_t x = cell(lo.x); x <= cell(hi.x); ++x)
            highest = std::max(highest, gpu.quadtreeLevels[level][z * side + x].maxNormH);
    return highest * asset.GetMaxHeight() + 0.01f;
}

void TerrainCache::RebuildTreeSpatialChunks(TerrainGPUData& gpu, const TerrainAsset& asset, bool rebuildProtos, bool forceAll)
{

    const auto& instances = asset.GetTreeInstances();
    const auto& protos = asset.GetTreePrototypes();
    if (protos.empty())
    {
        gpu.treeProtoCache.clear();
        gpu.treeChunks.clear();
        return;
    }

    if (rebuildProtos || gpu.treeProtoCache.size() != protos.size())
    {
        gpu.treeProtoCache.clear();
        gpu.treeProtoCache.resize(protos.size());
        for (size_t p = 0; p < protos.size(); ++p)
            gpu.treeProtoCache[p] = BuildTerrainVisuals(protos[p]);
    }

    if (instances.empty())
    {
        gpu.treeChunks.clear();
        return;
    }

    gpu.treeChunks.resize(TREE_GRID_COUNT);
    for (size_t c = 0; c < TREE_GRID_COUNT; ++c)
    {
        const auto& cell = asset.GetTreeCells()[c];
        if (!forceAll && cell.renderRevision <= gpu.uploadedTreeRevision)
            continue;
        auto& chunk = gpu.treeChunks[c];
        chunk.localAABB = AABB{};
        chunk.cachedInstances.clear();
        chunk.cachedInstances.reserve(cell.indices.size());
        for (uint32_t index : cell.indices)
        {
            const auto& inst = instances[index];
            if (inst.prototypeIndex >= protos.size())
                continue;
            const auto& cache = gpu.treeProtoCache[inst.prototypeIndex];
            if (!cache.valid || cache.parts.empty() || asset.IsHoleAtUV(inst.normalizedXZ.x, inst.normalizedXZ.y))
                continue;
            const auto model = asset.GetTreeLocalMatrix(protos[inst.prototypeIndex], inst);
            const auto bounds = cache.combinedLocalAABB.CalculateWorldAABB(model);
            chunk.cachedInstances.push_back({ inst.prototypeIndex, glm::vec3(model[3]), model, bounds,
                TreeGroundCeiling(gpu, asset, bounds) });
            ExpandAABBWithBox(chunk.localAABB, bounds);
        }
    }
}

void TerrainCache::BuildQuadtreeFull(TerrainGPUData& gpu, const TerrainAsset& asset)
{
    uint32_t quads = asset.GetQuadCountPerSide();
    gpu.leavesPerSide = std::max(1u, quads / PATCH_QUADS);

    uint32_t levels = 1;
    uint32_t temp = gpu.leavesPerSide;
    while (temp > 1)
    {
        temp >>= 1;
        ++levels;
    }
    gpu.maxTreeLOD = levels - 1;
    gpu.quadtreeLevels.resize(levels);

    const uint32_t heightRes = asset.GetHeightResolution();
    const auto& heights = asset.GetHeights();
    const uint32_t leafQuads = quads / gpu.leavesPerSide;

    gpu.quadtreeLevels[0].resize(static_cast<size_t>(gpu.leavesPerSide) * gpu.leavesPerSide);
    for (uint32_t lz = 0; lz < gpu.leavesPerSide; ++lz)
    {
        uint32_t startZ = lz * leafQuads;
        uint32_t endZ = std::min(heightRes - 1, startZ + leafQuads);

        for (uint32_t lx = 0; lx < gpu.leavesPerSide; ++lx)
        {
            uint32_t startX = lx * leafQuads;
            uint32_t endX = std::min(heightRes - 1, startX + leafQuads);

            float minH = 1.0f;
            float maxH = 0.0f;
            for (uint32_t z = startZ; z <= endZ; ++z)
            {
                const float* row = heights.data() + static_cast<size_t>(z) * heightRes;
                for (uint32_t x = startX; x <= endX; ++x)
                {
                    float h = row[x];
                    minH = std::min(minH, h);
                    maxH = std::max(maxH, h);
                }
            }

            gpu.quadtreeLevels[0][static_cast<size_t>(lz) * gpu.leavesPerSide + lx] = { minH, maxH };
        }
    }

    for (uint32_t lvl = 1; lvl < levels; ++lvl)
    {
        uint32_t side = gpu.leavesPerSide >> lvl;
        uint32_t prevSide = gpu.leavesPerSide >> (lvl - 1);
        gpu.quadtreeLevels[lvl].resize(static_cast<size_t>(side) * side);

        for (uint32_t nz = 0; nz < side; ++nz)
        {
            for (uint32_t nx = 0; nx < side; ++nx)
            {
                const auto& c00 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 0) * prevSide + (nx * 2 + 0)];
                const auto& c10 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 0) * prevSide + (nx * 2 + 1)];
                const auto& c01 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 1) * prevSide + (nx * 2 + 0)];
                const auto& c11 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 1) * prevSide + (nx * 2 + 1)];

                TerrainQuadNodeBounds b;
                b.minNormH = std::min(std::min(c00.minNormH, c10.minNormH), std::min(c01.minNormH, c11.minNormH));
                b.maxNormH = std::max(std::max(c00.maxNormH, c10.maxNormH), std::max(c01.maxNormH, c11.maxNormH));
                gpu.quadtreeLevels[lvl][static_cast<size_t>(nz) * side + nx] = b;
            }
        }
    }
}

void TerrainCache::UpdateQuadtreeRegion(TerrainGPUData& gpu, const TerrainAsset& asset, const TerrainDirtyRect& rect)
{
    if (gpu.quadtreeLevels.empty() || !rect.valid)
    {
        BuildQuadtreeFull(gpu, asset);
        return;
    }

    uint32_t quads = asset.GetQuadCountPerSide();
    uint32_t leafQuads = std::max(1u, quads / gpu.leavesPerSide);
    const uint32_t heightRes = asset.GetHeightResolution();
    const auto& heights = asset.GetHeights();

    uint32_t minLeafX = rect.minX > 0 ? (rect.minX - 1) / leafQuads : 0;
    uint32_t minLeafZ = rect.minZ > 0 ? (rect.minZ - 1) / leafQuads : 0;
    uint32_t maxLeafX = std::min(gpu.leavesPerSide - 1, rect.maxX / leafQuads);
    uint32_t maxLeafZ = std::min(gpu.leavesPerSide - 1, rect.maxZ / leafQuads);

    for (uint32_t lz = minLeafZ; lz <= maxLeafZ; ++lz)
    {
        uint32_t startZ = lz * leafQuads;
        uint32_t endZ = std::min(heightRes - 1, startZ + leafQuads);
        for (uint32_t lx = minLeafX; lx <= maxLeafX; ++lx)
        {
            uint32_t startX = lx * leafQuads;
            uint32_t endX = std::min(heightRes - 1, startX + leafQuads);

            float minH = 1.0f;
            float maxH = 0.0f;
            for (uint32_t z = startZ; z <= endZ; ++z)
            {
                const float* row = heights.data() + static_cast<size_t>(z) * heightRes;
                for (uint32_t x = startX; x <= endX; ++x)
                {
                    float h = row[x];
                    minH = std::min(minH, h);
                    maxH = std::max(maxH, h);
                }
            }
            gpu.quadtreeLevels[0][static_cast<size_t>(lz) * gpu.leavesPerSide + lx] = { minH, maxH };
        }
    }

    uint32_t curMinX = minLeafX;
    uint32_t curMinZ = minLeafZ;
    uint32_t curMaxX = maxLeafX;
    uint32_t curMaxZ = maxLeafZ;

    for (size_t lvl = 1; lvl < gpu.quadtreeLevels.size(); ++lvl)
    {
        curMinX >>= 1;
        curMinZ >>= 1;
        curMaxX >>= 1;
        curMaxZ >>= 1;

        uint32_t side = gpu.leavesPerSide >> lvl;
        uint32_t prevSide = gpu.leavesPerSide >> (lvl - 1);

        for (uint32_t nz = curMinZ; nz <= curMaxZ; ++nz)
        {
            for (uint32_t nx = curMinX; nx <= curMaxX; ++nx)
            {
                const auto& c00 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 0) * prevSide + (nx * 2 + 0)];
                const auto& c10 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 0) * prevSide + (nx * 2 + 1)];
                const auto& c01 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 1) * prevSide + (nx * 2 + 0)];
                const auto& c11 = gpu.quadtreeLevels[lvl - 1][(nz * 2 + 1) * prevSide + (nx * 2 + 1)];

                TerrainQuadNodeBounds b;
                b.minNormH = std::min(std::min(c00.minNormH, c10.minNormH), std::min(c01.minNormH, c11.minNormH));
                b.maxNormH = std::max(std::max(c00.maxNormH, c10.maxNormH), std::max(c01.maxNormH, c11.maxNormH));
                gpu.quadtreeLevels[lvl][static_cast<size_t>(nz) * side + nx] = b;
            }
        }
    }
}

void TerrainCache::SelectCDLODNodes(
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const glm::mat4& worldMatrix,
    const glm::vec3& lodCameraPos,
    const Frustum* cullFrustum,
    float lodDistanceMultiplier,
    int maxAllowedLODLevels,
    std::vector<TerrainCDLODInstance>& outInstances) const
{
    outInstances.clear();
    if (gpu.quadtreeLevels.empty())
        return;

    const float worldW = asset.GetWorldWidth();
    const float worldL = asset.GetWorldLength();
    const float maxH = asset.GetMaxHeight();

    float scaleX = glm::length(glm::vec3(worldMatrix[0]));
    float scaleZ = glm::length(glm::vec3(worldMatrix[2]));
    float maxScaleXZ = std::max(0.01f, std::max(scaleX, scaleZ));

    float leafWorldSize = (std::max(worldW, worldL) / static_cast<float>(gpu.leavesPerSide)) * maxScaleXZ;
    float baseRange = std::max(leafWorldSize * 2.0f, std::max(48.0f, 3.5f * leafWorldSize) * std::max(0.1f, lodDistanceMultiplier));

    uint32_t maxLOD = gpu.maxTreeLOD;
    uint32_t allowedSpan = static_cast<uint32_t>(std::clamp(maxAllowedLODLevels, 1, 10));
    uint32_t minLOD = (maxLOD + 1 > allowedSpan) ? (maxLOD + 1 - allowedSpan) : 0;

    std::array<float, 12> lodRanges{};
    for (uint32_t l = 0; l <= maxLOD && l < lodRanges.size(); ++l)
    {
        lodRanges[l] = baseRange * static_cast<float>(1u << l);
    }

    auto traverse = [&](auto& self, uint32_t level, uint32_t nx, uint32_t nz) -> void
    {
        uint32_t side = gpu.leavesPerSide >> level;
        const TerrainQuadNodeBounds& bounds = gpu.quadtreeLevels[level][static_cast<size_t>(nz) * side + nx];

        float invSide = 1.0f / static_cast<float>(side);
        glm::vec2 uvMin(static_cast<float>(nx) * invSide, static_cast<float>(nz) * invSide);
        glm::vec2 uvMax(static_cast<float>(nx + 1) * invSide, static_cast<float>(nz + 1) * invSide);

        AABB localBox(
            glm::vec3((uvMin.x - 0.5f) * worldW, bounds.minNormH * maxH - 0.05f, (uvMin.y - 0.5f) * worldL),
            glm::vec3((uvMax.x - 0.5f) * worldW, bounds.maxNormH * maxH + 0.05f, (uvMax.y - 0.5f) * worldL)
        );
        AABB worldBox = localBox.CalculateWorldAABB(worldMatrix);

        if (cullFrustum && !cullFrustum->Intersects(worldBox))
            return;

        glm::vec3 closestPt = glm::clamp(lodCameraPos, worldBox.min, worldBox.max);
        float dist = glm::distance(lodCameraPos, closestPt);

        if (level > minLOD && level > 0 && dist < lodRanges[level - 1])
        {
            self(self, level - 1, nx * 2 + 0, nz * 2 + 0);
            self(self, level - 1, nx * 2 + 1, nz * 2 + 0);
            self(self, level - 1, nx * 2 + 0, nz * 2 + 1);
            self(self, level - 1, nx * 2 + 1, nz * 2 + 1);
            return;
        }

        TerrainCDLODInstance inst;
        inst.offsetScaleLOD = glm::vec4(uvMin.x, uvMin.y, invSide, static_cast<float>(level));
        if (level < maxLOD)
        {
            float morphEnd = lodRanges[level];
            float morphStart = morphEnd * 0.78f;
            inst.morphConsts = glm::vec2(morphStart, 1.0f / std::max(0.001f, morphEnd - morphStart));
        }
        else
        {
            inst.morphConsts = glm::vec2(1e9f, 1.0f);
        }

        outInstances.push_back(inst);
    };

    traverse(traverse, maxLOD, 0, 0);
}

void TerrainCache::BindTerrainUniformsAndTextures(
    Shader& shader,
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    const TerrainComponent& terrain,
    const glm::vec3& morphCamPos,
    bool bindLayerArrays, bool forProps) const
{
    shader.setMat4("u_Model", transform.GetWorldMatrix());
    shader.setMat3("u_NormalMatrix", transform.GetNormalMatrix());
    shader.setVec3("u_TerrainDims", glm::vec3(asset.GetWorldWidth(), asset.GetMaxHeight(), asset.GetWorldLength()));

    float hRes = static_cast<float>(asset.GetHeightResolution());
    shader.setVec2("u_HeightMapTexel", glm::vec2(hRes, std::max(1.0f, hRes - 1.0f)));
    shader.setFloat("u_PatchGridQuads", static_cast<float>(PATCH_QUADS));
    shader.setVec3("u_MorphCamPos", morphCamPos);

    const GLuint heightUnit = forProps ? 19 : 3;
    glBindSampler(heightUnit, 0);
    glBindTextureUnit(heightUnit, gpu.heightTex);
    if (forProps)
        shader.setMat4("u_WorldToTerrain", glm::inverse(transform.GetWorldMatrix()));
    else
    {
        glBindSampler(4, 0);
        glBindTextureUnit(4, gpu.holeTex);
    }

    if (!bindLayerArrays)
        return;

    shader.setFloat("u_AntiTilingStrength", terrain.antiTilingStrength);
    shader.setFloat("u_TriplanarSlopeThreshold", terrain.triplanarSlopeThreshold);

    const unsigned int layerSamplerID = Sampler(MakeTerrainLayerSamplerDesc(asset.GetLayerTextureFilter())).GetID();
    const GLuint firstLayerUnit = forProps ? 20 : 0;
    for (GLuint i = 0; i < 3; ++i)
        glBindSampler(firstLayerUnit + i, layerSamplerID);
    glBindSampler(5, 0);
    glBindSampler(18, 0);

    glBindTextureUnit(firstLayerUnit, gpu.albedoHeightArray);
    glBindTextureUnit(firstLayerUnit + 1, gpu.normalArray);
    glBindTextureUnit(firstLayerUnit + 2, gpu.armArray);
    glBindTextureUnit(5, gpu.splatTex0);
    glBindTextureUnit(18, gpu.splatTex1);

    std::array<glm::vec4, MAX_TERRAIN_LAYERS> layerTint{};
    std::array<glm::vec4, MAX_TERRAIN_LAYERS> layerTile{};
    std::array<glm::vec4, MAX_TERRAIN_LAYERS> layerPBR{};
    std::array<glm::vec4, MAX_TERRAIN_LAYERS> layerBlend{};
    std::array<glm::vec4, MAX_TERRAIN_LAYERS> layerAutoSlope{};
    std::array<glm::vec4, MAX_TERRAIN_LAYERS> layerTexFlags{};

    const float normalStrength = terrain.shadingMode == ShadingMode::Toon ? terrain.toonNormalStrength : 1.0f;
    const auto& layers = asset.GetLayers();
    for (size_t i = 0; i < MAX_TERRAIN_LAYERS; ++i)
    {
        const TerrainLayer& l = layers[i];
        layerTint[i] = l.tintColor;
        layerTile[i] = glm::vec4(
            1.0f / std::max(0.01f, l.tileSize.x),
            1.0f / std::max(0.01f, l.tileSize.y),
            l.tileOffset.x,
            l.tileOffset.y
        );
        layerPBR[i] = glm::vec4(l.roughness, l.metallic, l.ao, l.normalScale * normalStrength);
        layerBlend[i] = glm::vec4(
            l.heightBlendStrength,
            l.useTriplanar ? 1.0f : 0.0f,
            l.triplanarSharpness,
            l.enabled ? 1.0f : 0.0f
        );
        layerAutoSlope[i] = glm::vec4(
            l.autoBySlope ? 1.0f : 0.0f,
            l.minSlopeDeg,
            l.maxSlopeDeg,
            std::max(0.5f, l.slopeBlendDeg)
        );
        bool hasARM = l.armTextureUUID.IsValid() || l.roughnessTextureUUID.IsValid() || l.metallicTextureUUID.IsValid();
        layerTexFlags[i] = glm::vec4(
            l.albedoTextureUUID.IsValid() ? 1.0f : 0.0f,
            l.normalTextureUUID.IsValid() ? 1.0f : 0.0f,
            hasARM ? 1.0f : 0.0f,
            l.heightTextureUUID.IsValid() ? 1.0f : 0.0f
        );
    }

    auto uploadVec4Array = [&](const char* indexedName, const char* bareName, const glm::vec4* data) {
        GLint loc = shader.GetUniformLocation(indexedName);
        if (loc == -1) loc = shader.GetUniformLocation(bareName);
        if (loc != -1) glUniform4fv(loc, static_cast<GLsizei>(MAX_TERRAIN_LAYERS), glm::value_ptr(data[0]));
    };

    uploadVec4Array("u_LayerTint[0]", "u_LayerTint", layerTint.data());
    uploadVec4Array("u_LayerTile[0]", "u_LayerTile", layerTile.data());
    uploadVec4Array("u_LayerPBR[0]", "u_LayerPBR", layerPBR.data());
    uploadVec4Array("u_LayerBlend[0]", "u_LayerBlend", layerBlend.data());
    uploadVec4Array("u_LayerAutoSlope[0]", "u_LayerAutoSlope", layerAutoSlope.data());
    uploadVec4Array("u_LayerTexFlags[0]", "u_LayerTexFlags", layerTexFlags.data());
}

bool TerrainCache::PrepareSurfaceCache(TerrainGPUData& gpu, const TerrainAsset& asset,
    const TransformComponent& transform, const TerrainComponent& terrain) const
{
    constexpr int size = 1024;
    constexpr int rowsPerDispatch = 64;
    auto& cache = gpu.surface;
    const auto& world = transform.GetWorldMatrix();
    const glm::vec3 dims(asset.GetWorldWidth(), asset.GetMaxHeight(), asset.GetWorldLength());
    const glm::vec3 settings(terrain.antiTilingStrength, terrain.triplanarSlopeThreshold,
        terrain.shadingMode == ShadingMode::Toon ? terrain.toonNormalStrength : 1.0f);
    const int filter = static_cast<int>(asset.GetLayerTextureFilter());
    if (cache.heightRev != gpu.uploadedHeightRevision || cache.splatRev != gpu.uploadedSplatRevision ||
        cache.layerRev != gpu.uploadedLayerRevision || cache.world != world || cache.dimensions != dims ||
        cache.settings != settings || cache.filter != filter)
    {
        cache.heightRev = gpu.uploadedHeightRevision;
        cache.splatRev = gpu.uploadedSplatRevision;
        cache.layerRev = gpu.uploadedLayerRevision;
        cache.world = world;
        cache.dimensions = dims;
        cache.settings = settings;
        cache.filter = filter;
        cache.rows = cache.stableFrames = 0;
    }
    if (cache.rows == size) return true;
    if (cache.lastFrame == m_SurfaceFrame) return false;
    cache.lastFrame = m_SurfaceFrame;
    if (cache.stableFrames < 8)
    {
        ++cache.stableFrames;
        return false;
    }
    Shader& bake = ShaderManager::Get("TerrainSurfaceBake");
    if (!bake.ID) return false;
    if (!cache.maps[0])
    {
        glCreateTextures(GL_TEXTURE_2D, 2, cache.maps);
        for (GLuint map : cache.maps)
        {
            glTextureStorage2D(map, 11, GL_RGBA8, size, size);
            glTextureParameteri(map, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(map, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTextureParameteri(map, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTextureParameteri(map, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
    }
    bake.use();
    BindTerrainUniformsAndTextures(bake, gpu, asset, transform, terrain, glm::vec3(0.0f), true);
    bake.setInt("u_Row", cache.rows);
    for (GLuint i = 0; i < 2; ++i)
        glBindImageTexture(i, cache.maps[i], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
    glDispatchCompute(size / 8, rowsPerDispatch / 8, 1);
    for (GLuint i = 0; i < 2; ++i)
        glBindImageTexture(i, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
    cache.rows += rowsPerDispatch;
    if (cache.rows != size) return false;
    glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    for (GLuint map : cache.maps) glGenerateTextureMipmap(map);
    cache.hasBaked = true;
    return true;
}

void TerrainCache::BindSurfaceCache(Shader& shader, const TerrainGPUData& gpu, bool ready)
{
    shader.setBool("u_SurfaceReady", ready);
    if (!ready) return;
    for (GLuint i = 0; i < 2; ++i)
    {
        glBindSampler(21 + i, 0);
        glBindTextureUnit(21 + i, gpu.surface.maps[i]);
    }
}

void TerrainCache::UnbindTerrainTextures(bool unboundLayerArrays)
{
    glBindTextureUnit(3, 0);
    glBindTextureUnit(4, 0);
    if (unboundLayerArrays)
    {
        glBindSampler(0, 0);
        glBindSampler(1, 0);
        glBindSampler(2, 0);
        glBindTextureUnit(0, 0);
        glBindTextureUnit(1, 0);
        glBindTextureUnit(2, 0);
        glBindTextureUnit(5, 0);
        glBindTextureUnit(18, 0);
        glBindTextureUnit(21, 0);
        glBindTextureUnit(22, 0);
    }
}

void TerrainCache::DrawInstancedPatches(const std::vector<TerrainCDLODInstance>& instances)
{
    if (instances.empty() || m_GridVAO == 0 || m_PatchIndexCount == 0)
        return;

    const size_t base = m_InstanceVBOCursor;
    const size_t need = base + instances.size();

    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
    if (need > m_InstanceVBOCapacity)
    {
        m_InstanceVBOCapacity = std::max(need, m_InstanceVBOCapacity * 2);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_InstanceVBOCapacity * sizeof(TerrainCDLODInstance)), nullptr, GL_STREAM_DRAW);
    }

    glBufferSubData(
        GL_ARRAY_BUFFER,
        static_cast<GLintptr>(base * sizeof(TerrainCDLODInstance)),
        static_cast<GLsizeiptr>(instances.size() * sizeof(TerrainCDLODInstance)),
        instances.data()
    );
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    m_InstanceVBOCursor = need;

    glBindVertexArray(m_GridVAO);
    glDrawElementsInstancedBaseInstance(
        GL_TRIANGLES,
        static_cast<GLsizei>(m_PatchIndexCount),
        GL_UNSIGNED_INT,
        nullptr,
        static_cast<GLsizei>(instances.size()),
        static_cast<GLuint>(base)
    );
    glBindVertexArray(0);
}

void TerrainCache::ClearGrassDispatch(TerrainGPUData& gpu)
{
    for (auto& slot : gpu.grassSlots)
        slot.validDispatch = false;
}

void TerrainCache::UpdateFoliageInteractors(Scene* scene, const glm::vec3& cameraPos, bool enabled, float recoveryRate)
{
    if (!m_FoliageBendUBO)
        return;

    GPUFoliageBendUBO ubo{};
    if (!enabled || !scene)
    {
        if (scene != m_LastFoliageScene)
        {
            m_FoliageTracks.clear();
            m_FoliageTrailNodes.clear();
            m_LastFoliageScene = scene;
            m_LastFoliageSceneState = -1;
        }
        m_FoliageBendUBO->SetData(0, sizeof(GPUFoliageBendUBO), &ubo);
        m_FoliageBendUBO->Bind();
        return;
    }

    const SceneState state = scene->GetState();
    const int stateInt = static_cast<int>(state);
    if (scene != m_LastFoliageScene ||
        (m_LastFoliageSceneState != -1 && m_LastFoliageSceneState != stateInt &&
         (state == SceneState::EDIT || m_LastFoliageSceneState == static_cast<int>(SceneState::EDIT))))
    {
        m_FoliageTracks.clear();
        m_FoliageTrailNodes.clear();
    }
    m_LastFoliageScene = scene;
    m_LastFoliageSceneState = stateInt;

    const float dt = (state == SceneState::PAUSE) ? 0.0f : std::clamp(Time::GetDeltaTime(), 0.0f, 0.1f);
    if (dt > 0.0f && !m_FoliageTrailNodes.empty())
    {
        const float decay = std::exp(-dt * std::clamp(recoveryRate, 0.1f, 20.0f));
        size_t writeIdx = 0;
        for (size_t i = 0; i < m_FoliageTrailNodes.size(); ++i)
        {
            m_FoliageTrailNodes[i].strength *= decay;
            if (m_FoliageTrailNodes[i].strength >= 0.03f)
            {
                if (writeIdx != i)
                    m_FoliageTrailNodes[writeIdx] = m_FoliageTrailNodes[i];
                ++writeIdx;
            }
        }
        m_FoliageTrailNodes.resize(writeIdx);
    }

    struct LiveBender
    {
        uint32_t entityKey = 0;
        glm::vec3 feetPos{ 0.0f };
        float radius = 0.8f;
        float height = 1.8f;
        float strength = 1.0f;
        glm::vec2 velXZ{ 0.0f };
        bool hasExplicitVel = false;
        float distSqToCam = 0.0f;
    };

    auto& reg = scene->GetRegistry();
    std::vector<LiveBender> liveBenders;

    auto deriveColliderBounds = [&](entt::entity e, const glm::vec3& worldScale, float& outRadius, float& outHalfTotalY, glm::vec3& outOffset) -> bool
    {
        const float scaleXZ = std::max(0.01f, std::max(std::abs(worldScale.x), std::abs(worldScale.z)));
        const float scaleY = std::max(0.01f, std::abs(worldScale.y));

        if (auto* cap = reg.try_get<CapsuleColliderComponent>(e))
        {
            const float r = std::max(0.01f, cap->GetRadius()) * scaleXZ;
            const float hh = std::max(0.0f, cap->GetHalfHeight()) * scaleY;
            outRadius = r;
            outHalfTotalY = hh + r;
            outOffset = cap->GetOffset() * worldScale;
            return true;
        }
        if (auto* cyl = reg.try_get<CylinderColliderComponent>(e))
        {
            outRadius = std::max(0.01f, cyl->GetRadius()) * scaleXZ;
            outHalfTotalY = std::max(0.05f, cyl->GetHalfHeight()) * scaleY;
            outOffset = cyl->GetOffset() * worldScale;
            return true;
        }
        if (auto* sph = reg.try_get<SphereColliderComponent>(e))
        {
            const float r = std::max(0.01f, sph->GetRadius()) * std::max(scaleXZ, scaleY);
            outRadius = r;
            outHalfTotalY = r;
            outOffset = sph->GetOffset() * worldScale;
            return true;
        }
        if (auto* box = reg.try_get<BoxColliderComponent>(e))
        {
            const glm::vec3 halfExt = glm::abs(box->GetSize() * worldScale);
            outRadius = std::max(0.05f, std::max(halfExt.x, halfExt.z));
            outHalfTotalY = std::max(0.05f, halfExt.y);
            outOffset = box->GetOffset() * worldScale;
            return true;
        }
        return false;
    };

    auto cbView = reg.view<TransformComponent, CharacterBodyComponent>();
    for (auto e : cbView)
    {
        if (!scene->IsEntityActive(e))
            continue;

        const auto& transform = cbView.get<TransformComponent>(e);
        const auto& cb = cbView.get<CharacterBodyComponent>(e);

        const glm::vec3 worldPos = transform.GetWorldPosition();
        const glm::quat worldRot = transform.GetWorldRotation();
        const glm::vec3 worldScale = transform.GetWorldScale();
        const float scaleXZ = std::max(0.01f, std::max(std::abs(worldScale.x), std::abs(worldScale.z)));
        const float scaleY = std::max(0.01f, std::abs(worldScale.y));

        float colRadius = 0.45f * scaleXZ;
        float colHalfTotalY = 0.9f * scaleY;
        glm::vec3 colOffset(0.0f);
        deriveColliderBounds(e, worldScale, colRadius, colHalfTotalY, colOffset);

        const glm::vec3 center = worldPos + worldRot * (cb.shapeOffset + colOffset);
        const glm::vec3 feetPos(center.x, center.y - colHalfTotalY, center.z);
        const float radius = std::max(0.55f, colRadius * 1.6f + 0.35f);

        LiveBender b;
        b.entityKey = static_cast<uint32_t>(e);
        b.feetPos = feetPos;
        b.radius = radius;
        b.height = std::max(0.3f, colHalfTotalY * 2.0f);
        b.strength = 1.0f;
        if (cb.character)
        {
            const JPH::Vec3 v = cb.character->GetLinearVelocity();
            b.velXZ = glm::vec2(v.GetX(), v.GetZ());
            b.hasExplicitVel = true;
        }
        const glm::vec3 diff = feetPos - cameraPos;
        b.distSqToCam = glm::dot(diff, diff);
        liveBenders.push_back(b);
    }

    auto navView = reg.view<TransformComponent, NavMeshAgentComponent>(entt::exclude<CharacterBodyComponent>);
    for (auto e : navView)
    {
        if (!scene->IsEntityActive(e))
            continue;

        const auto& transform = navView.get<TransformComponent>(e);
        const auto& agent = navView.get<NavMeshAgentComponent>(e);

        const glm::vec3 worldPos = transform.GetWorldPosition();
        const glm::quat worldRot = transform.GetWorldRotation();
        const glm::vec3 worldScale = transform.GetWorldScale();
        const float scaleXZ = std::max(0.01f, std::max(std::abs(worldScale.x), std::abs(worldScale.z)));
        const float scaleY = std::max(0.01f, std::abs(worldScale.y));

        float colRadius = std::max(0.1f, agent.radius) * scaleXZ;
        float colHalfTotalY = std::max(0.15f, agent.height * 0.5f) * scaleY;
        glm::vec3 colOffset(0.0f);
        glm::vec3 feetPos = worldPos;
        if (deriveColliderBounds(e, worldScale, colRadius, colHalfTotalY, colOffset))
        {
            const glm::vec3 center = worldPos + worldRot * colOffset;
            feetPos = glm::vec3(center.x, center.y - colHalfTotalY, center.z);
        }

        LiveBender b;
        b.entityKey = static_cast<uint32_t>(e);
        b.feetPos = feetPos;
        b.radius = std::max(0.55f, colRadius * 1.6f + 0.35f);
        b.height = std::max(0.3f, colHalfTotalY * 2.0f);
        b.strength = 1.0f;
        b.velXZ = glm::vec2(agent.velocity.x, agent.velocity.z);
        b.hasExplicitVel = true;
        const glm::vec3 diff = feetPos - cameraPos;
        b.distSqToCam = glm::dot(diff, diff);
        liveBenders.push_back(b);
    }

    for (auto& b : liveBenders)
    {
        auto it = m_FoliageTracks.find(b.entityKey);
        if (it != m_FoliageTracks.end())
        {
            auto& track = it.value();
            if (!b.hasExplicitVel && dt > 1e-4f)
                b.velXZ = (glm::vec2(b.feetPos.x, b.feetPos.z) - glm::vec2(track.prevFeetPos.x, track.prevFeetPos.z)) / dt;

            const glm::vec2 deltaXZ(b.feetPos.x - track.lastTrailPos.x, b.feetPos.z - track.lastTrailPos.z);
            const float dist = glm::length(deltaXZ);
            if (state == SceneState::PLAY && dist >= 0.32f && dist <= 5.0f)
            {
                FoliageTrailNode node;
                node.feetPos = glm::mix(track.lastTrailPos, b.feetPos, 0.35f);
                node.radius = b.radius * 0.92f;
                node.dirBias = (deltaXZ / dist) * 0.85f;
                node.height = b.height;
                node.strength = b.strength * 0.85f;
                m_FoliageTrailNodes.push_back(node);
                track.lastTrailPos = b.feetPos;
            }
            else if (dist > 5.0f || state == SceneState::EDIT)
            {
                track.lastTrailPos = b.feetPos;
            }
            track.prevFeetPos = b.feetPos;
            track.seenFrame = m_SurfaceFrame;
        }
        else
        {
            FoliageInteractorTrack track;
            track.lastTrailPos = b.feetPos;
            track.prevFeetPos = b.feetPos;
            track.seenFrame = m_SurfaceFrame;
            m_FoliageTracks.emplace(b.entityKey, track);
        }
    }

    for (auto it = m_FoliageTracks.begin(); it != m_FoliageTracks.end(); )
    {
        if (it->second.seenFrame != m_SurfaceFrame)
            it = m_FoliageTracks.erase(it);
        else
            ++it;
    }

    if (m_FoliageTrailNodes.size() > 64)
    {
        std::sort(m_FoliageTrailNodes.begin(), m_FoliageTrailNodes.end(),
            [](const FoliageTrailNode& a, const FoliageTrailNode& b) { return a.strength > b.strength; });
        m_FoliageTrailNodes.resize(64);
    }

    std::sort(liveBenders.begin(), liveBenders.end(),
        [](const LiveBender& a, const LiveBender& b) { return a.distSqToCam < b.distSqToCam; });

    int outCount = 0;
    for (const auto& b : liveBenders)
    {
        if (outCount >= MAX_FOLIAGE_BENDERS)
            break;

        const float speed = glm::length(b.velXZ);
        const float speedBias = std::min(1.0f, speed / 4.0f);
        const glm::vec2 dirBias = (speed > 0.05f) ? (b.velXZ / speed) * speedBias : glm::vec2(0.0f);

        ubo.benders[outCount].posRadius = glm::vec4(b.feetPos, b.radius);
        ubo.benders[outCount].dirHeightStr = glm::vec4(dirBias.x, dirBias.y, b.height, b.strength);
        ++outCount;
    }

    if (outCount < MAX_FOLIAGE_BENDERS && !m_FoliageTrailNodes.empty())
    {
        std::vector<size_t> trailOrder(m_FoliageTrailNodes.size());
        for (size_t i = 0; i < trailOrder.size(); ++i)
            trailOrder[i] = i;

        auto scoreNode = [&](size_t idx) -> float {
            const auto& n = m_FoliageTrailNodes[idx];
            const glm::vec3 d = n.feetPos - cameraPos;
            const float distSq = glm::dot(d, d);
            return n.strength / (1.0f + distSq * 0.002f);
        };

        std::sort(trailOrder.begin(), trailOrder.end(),
            [&](size_t a, size_t b) { return scoreNode(a) > scoreNode(b); });

        for (size_t idx : trailOrder)
        {
            if (outCount >= MAX_FOLIAGE_BENDERS)
                break;
            const auto& n = m_FoliageTrailNodes[idx];
            ubo.benders[outCount].posRadius = glm::vec4(n.feetPos, n.radius);
            ubo.benders[outCount].dirHeightStr = glm::vec4(n.dirBias.x, n.dirBias.y, n.height, n.strength);
            ++outCount;
        }
    }

    ubo.count = outCount;
    m_FoliageBendUBO->SetData(0, sizeof(GPUFoliageBendUBO), &ubo);
    m_FoliageBendUBO->Bind();
}

void TerrainCache::DispatchGrassForCamera(
    TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    const TerrainComponent& terrain,
    Camera& camera,
    GLuint hizTexture,
    glm::ivec2 hizSize,
    int hizMaxMip)
{
    m_FrameWindTime = static_cast<float>(Time::GetCurrentTime());

    const auto& protos = asset.GetGrassPrototypes();
    if (!terrain.drawGrass || protos.empty() || gpu.grassDensityArray == 0)
    {
        for (auto& slot : gpu.grassSlots)
            slot.validDispatch = false;
        return;
    }

    if (gpu.grassSlots.size() < protos.size())
        gpu.grassSlots.resize(protos.size());

    Shader* cullShaderPtr = nullptr;
    const glm::mat4 worldMat = transform.GetWorldMatrix();
    const glm::mat4 invWorld = glm::inverse(worldMat);
    const glm::vec4 camLocal4 = invWorld * glm::vec4(camera.Position, 1.0f);
    const glm::vec2 camLocalXZ(camLocal4.x, camLocal4.z);
    constexpr size_t grassInstStride = sizeof(glm::vec4) * 3;
    bool dispatchedAny = false;

    for (size_t i = 0; i < protos.size(); ++i)
    {
        const TerrainGrassPrototype& proto = protos[i];
        TerrainGrassDispatchSlot& slot = gpu.grassSlots[i];
        slot.validDispatch = false;

        if (i < gpu.grassLayerHasDensity.size() && gpu.grassLayerHasDensity[i] == 0)
            continue;
        if (proto.densityMultiplier <= 0.01f || proto.maxDistance <= 0.5f)
            continue;

        if (slot.visuals.prefabUUID != proto.prefabUUID || slot.cachedMeshUUID != proto.meshUUID ||
            slot.cachedMaterialUUID != proto.materialUUID || (!slot.visuals.valid && !slot.visuals.prefabRef))
        {
            slot.cachedMeshUUID = proto.meshUUID;
            slot.cachedMaterialUUID = proto.materialUUID;
            slot.visuals = BuildTerrainVisuals(proto, m_DefaultGrassMesh);
            if (slot.visuals.valid)
            {
                const auto& bounds = slot.visuals.combinedLocalAABB;
                slot.meshHeight = std::max(0.1f, bounds.max.y - bounds.min.y);
            }
            else if (!slot.visuals.prefabRef && m_DefaultGrassMesh)
            {
                slot.meshHeight = 1.0f;
                slot.visuals.valid = !proto.meshUUID.IsValid() && !proto.prefabUUID.IsValid();
            }
        }

        if (slot.cachedAlbedoUUID != proto.albedoTextureUUID ||
            (proto.albedoTextureUUID.IsValid() && !slot.albedoTextureAsset))
        {
            slot.cachedAlbedoUUID = proto.albedoTextureUUID;
            if (proto.albedoTextureUUID.IsValid())
                slot.albedoTextureAsset = AssetManager::Get().GetAsset<TextureAsset>(proto.albedoTextureUUID);
            else
                slot.albedoTextureAsset.Reset();
        }

        if (slot.visuals.parts.empty())
            continue;

        if (!cullShaderPtr)
        {
            cullShaderPtr = &ShaderManager::Get("GrassCull");
            cullShaderPtr->use();
            cullShaderPtr->setBool("u_HasHoles", asset.HasAnyHoles());
            cullShaderPtr->setMat4("u_TerrainModel", worldMat);
            cullShaderPtr->setMat3("u_TerrainNormalMatrix", transform.GetNormalMatrix());
            cullShaderPtr->setVec3("u_TerrainDims", glm::vec3(asset.GetWorldWidth(), asset.GetMaxHeight(), asset.GetWorldLength()));
            float hRes = static_cast<float>(asset.GetHeightResolution());
            cullShaderPtr->setVec2("u_HeightMapTexel", glm::vec2(hRes, std::max(1.0f, hRes - 1.0f)));
            camera.UpdateFrustum();
            cullShaderPtr->setVec3("u_CameraPos", camera.Position);
            glm::mat4 proj = camera.GetProjectionMatrix();
            proj[2][0] += camera.jitterOffset.x;
            proj[2][1] += camera.jitterOffset.y;
            cullShaderPtr->setMat4("u_ViewProj", proj * camera.GetViewMatrix());

            GLint locPlanes = cullShaderPtr->GetUniformLocation("u_FrustumPlanes[0]");
            if (locPlanes == -1) locPlanes = cullShaderPtr->GetUniformLocation("u_FrustumPlanes");
            if (locPlanes != -1)
                glUniform4fv(locPlanes, 6, glm::value_ptr(camera.frustum.planes[0]));

            glBindSampler(0, 0);
            glBindSampler(1, 0);
            glBindSampler(2, 0);
            glBindSampler(3, 0);
            glBindTextureUnit(0, gpu.heightTex);
            glBindTextureUnit(1, gpu.holeTex);
            glBindTextureUnit(2, gpu.grassDensityArray);
            glBindTextureUnit(3, hizTexture);
            glUniform2i(cullShaderPtr->GetUniformLocation("u_HiZSize"), hizSize.x, hizSize.y);
            cullShaderPtr->setInt("u_HiZMaxMip", hizMaxMip);
        }

        if (slot.indirectBO == 0)
        {
            glGenBuffers(1, &slot.indirectBO);
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, slot.indirectBO);
            glBufferData(GL_DRAW_INDIRECT_BUFFER, sizeof(GLDrawElementsIndirectCommand), nullptr, GL_DYNAMIC_DRAW);
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
        }

        if (slot.instanceSSBO == 0 || slot.maxInstances != MAX_GRASS_INSTANCES_PER_PROTO)
        {
            if (slot.instanceSSBO == 0)
                glGenBuffers(1, &slot.instanceSSBO);
            slot.maxInstances = MAX_GRASS_INSTANCES_PER_PROTO;
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, slot.instanceSSBO);
            glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(slot.maxInstances * grassInstStride), nullptr, GL_DYNAMIC_DRAW);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        }

        GLDrawElementsIndirectCommand resetCmd{};
        resetCmd.count = slot.visuals.parts.front().gpuMesh->indexCount;
        resetCmd.instanceCount = 0;
        resetCmd.firstIndex = 0;
        resetCmd.baseVertex = 0;
        resetCmd.baseInstance = 0;

        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, slot.indirectBO);
        glBufferSubData(GL_DRAW_INDIRECT_BUFFER, 0, sizeof(resetCmd), &resetCmd);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);

        float cellStep = 1.0f / std::sqrt(std::clamp(proto.densityMultiplier, 0.05f, 25.0f));
        float maxDist = std::min(proto.maxDistance, 250.0f);
        uint32_t gridSide = std::min<uint32_t>(512u, static_cast<uint32_t>(std::ceil((maxDist * 2.0f) / cellStep)) + 2u);
        glm::ivec2 centerCell(
            static_cast<int>(std::floor(camLocalXZ.x / cellStep)),
            static_cast<int>(std::floor(camLocalXZ.y / cellStep)));
        int halfGrid = static_cast<int>(gridSide / 2u);
        glm::ivec2 originCell = centerCell - glm::ivec2(halfGrid, halfGrid);

        GLint locOrigin = cullShaderPtr->GetUniformLocation("u_GridOriginCell");
        if (locOrigin != -1)
            glUniform2i(locOrigin, originCell.x, originCell.y);
        cullShaderPtr->setFloat("u_CellStep", cellStep);
        cullShaderPtr->setUInt("u_GridSide", gridSide);
        const auto& bounds = slot.visuals.combinedLocalAABB;
        const float prefabRadius = slot.visuals.prefabRef
            ? glm::length(glm::max(glm::abs(bounds.min), glm::abs(bounds.max))) : 0.0f;
        cullShaderPtr->setFloat("u_PrefabRadius", prefabRadius);
        cullShaderPtr->setUInt("u_MaxInstances", slot.maxInstances);
        cullShaderPtr->setInt("u_ProtoIndex", static_cast<int>(i));
        cullShaderPtr->setVec2("u_WidthRange", glm::vec2(proto.minWidth, std::max(proto.minWidth, proto.maxWidth)));
        cullShaderPtr->setVec2("u_HeightRange", glm::vec2(proto.minHeight, std::max(proto.minHeight, proto.maxHeight)));
        cullShaderPtr->setVec2("u_DistanceFade", glm::vec2(maxDist, std::max(0.5f, proto.fadeRange)));

        float minCos = std::cos(glm::radians(std::clamp(proto.maxSlopeDeg, 0.0f, 89.9f)));
        float maxCos = std::cos(glm::radians(std::clamp(proto.minSlopeDeg, 0.0f, 89.9f)));
        cullShaderPtr->setVec2("u_SlopeCosRange", glm::vec2(std::min(minCos, maxCos), std::max(minCos, maxCos)));
        cullShaderPtr->setVec2("u_JitterRotRandom", glm::vec2(proto.positionJitter, proto.rotationRandomness));
        cullShaderPtr->setFloat("u_YOffset", proto.yOffset);
        cullShaderPtr->setVec2("u_ClumpParams", glm::vec2(std::clamp(proto.clumpStrength, 0.0f, 1.0f), std::max(0.5f, proto.clumpScale)));
        cullShaderPtr->setBool("u_UseHiZ", proto.hiZOcclusion && hizTexture != 0 && hizSize.x > 0 && hizSize.y > 0);
        cullShaderPtr->setBool("u_AlignToNormal", proto.alignToNormal);

        glm::vec3 meshBounds(0.35f, 0.0f, 1.0f);
        if (slot.visuals.valid && slot.visuals.combinedLocalAABB.IsValid())
        {
            const float halfXZ = std::max(
                std::max(std::abs(bounds.min.x), std::abs(bounds.max.x)),
                std::max(std::abs(bounds.min.z), std::abs(bounds.max.z)));
            meshBounds = glm::vec3(std::max(0.15f, halfXZ), bounds.min.y, std::max(0.1f, bounds.max.y));
        }
        cullShaderPtr->setVec3("u_MeshBounds", meshBounds);
        cullShaderPtr->setVec2("u_SwayMargin", glm::vec2(
            std::abs(proto.windStrength * terrain.globalWindMultiplier) * 1.45f,
            proto.tiltRandomness * 0.6f + (proto.enableBending ? 0.85f : 0.0f)));

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, slot.indirectBO);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, slot.instanceSSBO);

        uint32_t groups = (gridSide + 7u) / 8u;
        cullShaderPtr->dispatch(groups, groups, 1);

        slot.validDispatch = true;
        dispatchedAny = true;
    }

    if (dispatchedAny)
    {
        glMemoryBarrier(GL_COMMAND_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, 0);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
        glBindTextureUnit(0, 0);
        glBindTextureUnit(1, 0);
        glBindTextureUnit(2, 0);
        glBindTextureUnit(3, 0);
    }
}

static void ApplyGrassCullMode(CullMode mode)
{
    if (mode == CullMode::Disabled)
    {
        glDisable(GL_CULL_FACE);
    }
    else
    {
        glEnable(GL_CULL_FACE);
        glCullFace(mode == CullMode::Back ? GL_BACK : GL_FRONT);
    }
}

static void CleanupGrassCustomSamplers()
{
    glBindSampler(0, 0);
    glBindTextureUnit(0, 0);
    for (int slot = 18; slot < 28; ++slot)
    {
        glBindSampler(slot, 0);
        glBindTextureUnit(slot, 0);
    }
}

static void BindGrassCustomShaderUniforms(
    Shader& shader,
    const MaterialInstance& inst,
    const ShaderAsset& shaderAsset,
    const GPUShaderSet& shaderSet,
    bool bindEngineSamplers)
{
    int nextTextureSlot = 18;
    const auto& overrides = inst.GetCustomUniformOverrides();
    const auto& cached = inst.GetCachedCustomUniforms();

    for (const auto& uDef : shaderAsset.uniforms)
    {
        if (uDef.engineTexture != EngineTextureType::None)
        {
            if (bindEngineSamplers && uDef.hasCustomSampler)
            {
                auto itSampler = shaderSet.samplers.find(uDef.name);
                if (itSampler != shaderSet.samplers.end() && itSampler->second)
                {
                    if (uDef.engineTexture == EngineTextureType::Screen)
                        itSampler->second->Bind(14);
                    else if (uDef.engineTexture == EngineTextureType::Depth)
                        itSampler->second->Bind(15);
                    else if (uDef.engineTexture == EngineTextureType::Normal)
                        itSampler->second->Bind(16);
                }
            }
            continue;
        }

        CustomUniformValue val;
        if (auto itOver = overrides.find(uDef.name); itOver != overrides.end())
        {
            val = itOver->second;
        }
        else if (auto itCached = cached.find(uDef.name); itCached != cached.end())
        {
            val = itCached->second;
        }
        else
        {
            val.type = uDef.type;
            val.floatVal = uDef.floatVal;
            val.intVal = uDef.intVal;
            val.boolVal = uDef.boolVal;
            val.vec2Val = uDef.vec2Val;
            val.vec3Val = uDef.vec3Val;
            val.vec4Val = uDef.vec4Val;
            val.textureUUID = uDef.textureUUID;
        }

        switch (uDef.type)
        {
        case ShaderUniformType::Float:
            shader.setFloat(uDef.name, val.floatVal);
            break;
        case ShaderUniformType::Int:
            shader.setInt(uDef.name, val.intVal);
            break;
        case ShaderUniformType::Bool:
            shader.setBool(uDef.name, val.boolVal);
            break;
        case ShaderUniformType::Vec2:
            shader.setVec2(uDef.name, val.vec2Val);
            break;
        case ShaderUniformType::Vec3:
        case ShaderUniformType::Color3:
            shader.setVec3(uDef.name, val.vec3Val);
            break;
        case ShaderUniformType::Vec4:
        case ShaderUniformType::Color4:
            shader.setVec4(uDef.name, val.vec4Val);
            break;
        case ShaderUniformType::Texture2D:
            if (nextTextureSlot < 28)
            {
                shader.setInt(uDef.name, nextTextureSlot);
                if (val.textureUUID.IsValid())
                {
                    auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(val.textureUUID);
                    if (texAsset)
                        Renderer::GetResourceManager().GetOrUploadTexture(texAsset).Bind(nextTextureSlot);
                    else
                        Renderer::GetResourceManager().GetWhiteTexture().Bind(nextTextureSlot);
                }
                else
                {
                    Renderer::GetResourceManager().GetWhiteTexture().Bind(nextTextureSlot);
                }

                if (uDef.hasCustomSampler)
                {
                    auto itSampler = shaderSet.samplers.find(uDef.name);
                    if (itSampler != shaderSet.samplers.end() && itSampler->second)
                        itSampler->second->Bind(nextTextureSlot);
                }
                ++nextTextureSlot;
            }
            break;
        }
    }
}

static bool ResolveCustomGrassVariant(
    const std::shared_ptr<MaterialInstance>& material,
    int passKind,
    Shader*& outShader,
    Ref<ShaderAsset>& outShaderAsset,
    std::shared_ptr<GPUShaderSet>& outShaderSet)
{
    outShader = nullptr;
    outShaderAsset.Reset();
    outShaderSet.reset();
    if (!material)
        return false;

    Ref<ShaderAsset> cs = material->GetCustomShaderAsset();
    if (!cs || !cs->IsValid())
        return false;

    auto shaderSet = Renderer::GetResourceManager().GetOrCompileShader(cs);
    if (!shaderSet || !shaderSet->IsValid())
        return false;

    Ref<Shader> variant;
    if (passKind == 0) variant = shaderSet->grassGBufferShader;
    else if (passKind == 1) variant = shaderSet->grassShader;
    else variant = shaderSet->grassDirectionalShadowShader;

    if (!variant || variant->ID == 0)
        return false;

    outShader = variant.get();
    outShaderAsset = std::move(cs);
    outShaderSet = std::move(shaderSet);
    return true;
}

static void BindGrassCommonUniforms(
    Shader& shader,
    const TerrainGrassPrototype& proto,
    const TerrainComponent& terrain,
    const TerrainGrassDispatchSlot& slot,
    const std::shared_ptr<MaterialInstance>& material,
    float windTime)
{
    const bool usePartMaterial = slot.visuals.prefabRef && material;
    shader.setVec2("u_GrassUVScale", usePartMaterial ? material->GetUVScale() : glm::vec2(1.0f));
    shader.setVec2("u_GrassUVOffset", usePartMaterial ? material->GetUVOffset() : glm::vec2(0.0f));
    shader.setVec4("u_GrassColor", usePartMaterial ? material->GetAlbedoColor() : glm::vec4(1.0f));
    float rad = glm::radians(terrain.windDirectionDeg);
    glm::vec2 windDir(std::cos(rad), std::sin(rad));

    shader.setFloat("u_Time", windTime);
    shader.setVec2("u_WindDir", windDir);
    shader.setFloat("u_WindStrength", proto.windStrength * terrain.globalWindMultiplier);
    shader.setFloat("u_WindSpeed", proto.windSpeed);
    shader.setBool("u_AlignToNormal", proto.alignToNormal);
    shader.setFloat("u_MeshHeight", slot.meshHeight);
    shader.setFloat("u_TiltRandomness", proto.tiltRandomness);
    shader.setFloat("u_BendStrength", proto.enableBending ? 1.0f : 0.0f);

    Ref<TextureAsset> albAsset = (slot.albedoTextureAsset && slot.albedoTextureAsset->IsValid())
        ? slot.albedoTextureAsset
        : ((material && material->UsesAlbedoMap()) ? material->GetAlbedoTexture() : nullptr);
    float cutoff = (material && !slot.albedoTextureAsset && material->UsesAlbedoMap())
        ? material->GetAlphaCutoff()
        : proto.alphaCutoff;
    shader.setFloat("u_AlphaCutoff", cutoff);

    GLuint albID = (albAsset && albAsset->IsValid())
        ? Renderer::GetResourceManager().GetOrUploadTexture(albAsset).GetID()
        : 0;
    glBindSampler(0, 0);
    glBindTextureUnit(0, albID);
    if (albID != 0)
    {
        if (material)
            material->GetSampler().Bind(0);
        else
            Sampler().Bind(0);
    }

    shader.setBool("u_UseAlbedoMap", albID != 0);
}

static void DrawGrassPart(Shader& shader, const TerrainGrassDispatchSlot& slot, const TerrainTreeRenderPart& part)
{
    shader.setMat4("u_GrassPartTransform", part.localTransform);
    const glm::mat3 linear(part.localTransform);
    shader.setMat3("u_GrassPartNormal", part.isIdentityTransform || glm::determinant(linear) == 0.0f
        ? glm::mat3(1.0f) : glm::transpose(glm::inverse(linear)));
    if (slot.visuals.parts.size() > 1)
    {
        const GLuint count = part.gpuMesh->indexCount;
        glBufferSubData(GL_DRAW_INDIRECT_BUFFER, 0, sizeof(count), &count);
    }
    part.gpuMesh->Bind();
    glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, nullptr);
}

void TerrainCache::RenderGrassGeometry(
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TerrainComponent& terrain,
    entt::entity entityID,
    bool /*needsGBuffer*/,
    bool overdraw)
{
    const auto& protos = asset.GetGrassPrototypes();
    if (!terrain.drawGrass || protos.empty() || gpu.grassSlots.empty())
        return;

    if (m_FoliageBendUBO)
        m_FoliageBendUBO->Bind();

    Shader& defaultShader = ShaderManager::Get(overdraw ? "GrassGeometry_Overdraw" : "GrassGeometry");
    Shader* activeShader = nullptr;

    size_t count = std::min(protos.size(), gpu.grassSlots.size());
    for (size_t i = 0; i < count; ++i)
    {
        const auto& slot = gpu.grassSlots[i];
        if (!slot.validDispatch)
            continue;

        const auto& proto = protos[i];
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, slot.instanceSSBO);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, slot.indirectBO);
        for (const auto& part : slot.visuals.parts)
        {
            const auto& material = part.materialInstance;
            Shader* customShader = nullptr;
            Ref<ShaderAsset> customShaderAsset;
            std::shared_ptr<GPUShaderSet> customShaderSet;
            if (!overdraw && ResolveCustomGrassVariant(material, 0, customShader, customShaderAsset, customShaderSet))
            {
                if (activeShader != customShader)
                {
                    customShader->use();
                    activeShader = customShader;
                }
                CullMode cull = customShaderAsset->renderModes.hasCullMode
                    ? customShaderAsset->renderModes.cullMode
                    : material->GetCullMode();
                ApplyGrassCullMode(cull);

                customShader->setUInt("u_EntityID", static_cast<uint32_t>(entityID));
                customShader->setFloat("u_Time", m_FrameWindTime);
                customShader->setVec2("UVScale", material->GetUVScale());
                customShader->setVec2("UVOffset", material->GetUVOffset());
                customShader->setBool("u_AlignToNormal", proto.alignToNormal);
                customShader->setFloat("u_MeshHeight", slot.meshHeight);
                customShader->setFloat("u_TiltRandomness", proto.tiltRandomness);
                customShader->setFloat("u_BendStrength", proto.enableBending ? 1.0f : 0.0f);
                BindGrassCustomShaderUniforms(*customShader, *material, *customShaderAsset, *customShaderSet, false);
            }
            else
            {
                if (activeShader != &defaultShader)
                {
                    defaultShader.use();
                    defaultShader.setUInt("u_EntityID", static_cast<uint32_t>(entityID));
                    activeShader = &defaultShader;
                }
                glDisable(GL_CULL_FACE);
                BindGrassCommonUniforms(defaultShader, proto, terrain, slot, material, m_FrameWindTime);
            }

            DrawGrassPart(*activeShader, slot, part);
        }
    }

    glBindVertexArray(0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
    CleanupGrassCustomSamplers();
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}

void TerrainCache::RenderGrassPBR(
    Shader& grassPBRShader,
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    const TerrainComponent& terrain,
    const std::function<void(Shader&)>& bindGlobals)
{
    const auto& protos = asset.GetGrassPrototypes();
    if (!terrain.drawGrass || protos.empty() || gpu.grassSlots.empty())
        return;

    if (m_FoliageBendUBO)
        m_FoliageBendUBO->Bind();

    const glm::mat4 worldToTerrain = glm::inverse(transform.GetWorldMatrix());
    const glm::vec3 terrainDims(asset.GetWorldWidth(), asset.GetMaxHeight(), asset.GetWorldLength());
    const bool surfaceReady = gpu.surface.hasBaked && gpu.surface.maps[0] != 0;

    Shader* activeShader = &grassPBRShader;
    grassPBRShader.setBool("receiveShadows", terrain.receiveShadows);
    grassPBRShader.setMat4("u_WorldToTerrain", worldToTerrain);
    grassPBRShader.setVec3("u_TerrainDims", terrainDims);
    grassPBRShader.setBool("u_SurfaceReady", surfaceReady);
    glDisable(GL_CULL_FACE);

    size_t count = std::min(protos.size(), gpu.grassSlots.size());
    for (size_t i = 0; i < count; ++i)
    {
        const auto& slot = gpu.grassSlots[i];
        if (!slot.validDispatch)
            continue;

        const auto& proto = protos[i];
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, slot.instanceSSBO);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, slot.indirectBO);
        for (const auto& part : slot.visuals.parts)
        {
            const auto& material = part.materialInstance;
            Shader* customShader = nullptr;
            Ref<ShaderAsset> customShaderAsset;
            std::shared_ptr<GPUShaderSet> customShaderSet;
            if (ResolveCustomGrassVariant(material, 1, customShader, customShaderAsset, customShaderSet))
            {
                if (activeShader != customShader)
                {
                    if (bindGlobals)
                        bindGlobals(*customShader);
                    else
                        customShader->use();
                    activeShader = customShader;
                }
                CullMode cull = customShaderAsset->renderModes.hasCullMode
                    ? customShaderAsset->renderModes.cullMode
                    : material->GetCullMode();
                ApplyGrassCullMode(cull);

                customShader->setBool("receiveShadows", terrain.receiveShadows && material->GetReceiveShadows());
                customShader->setFloat("u_Time", m_FrameWindTime);
                customShader->setVec2("UVScale", material->GetUVScale());
                customShader->setVec2("UVOffset", material->GetUVOffset());
                customShader->setBool("u_AlignToNormal", proto.alignToNormal);
                customShader->setFloat("u_MeshHeight", slot.meshHeight);
                customShader->setFloat("u_TiltRandomness", proto.tiltRandomness);
                customShader->setFloat("u_BendStrength", proto.enableBending ? 1.0f : 0.0f);
                BindGrassCustomShaderUniforms(*customShader, *material, *customShaderAsset, *customShaderSet, true);
            }
            else
            {
                if (activeShader != &grassPBRShader)
                {
                    if (bindGlobals)
                        bindGlobals(grassPBRShader);
                    else
                        grassPBRShader.use();
                    activeShader = &grassPBRShader;
                }
                glDisable(GL_CULL_FACE);
                BindGrassCommonUniforms(grassPBRShader, proto, terrain, slot, material, m_FrameWindTime);
                grassPBRShader.setBool("receiveShadows", terrain.receiveShadows && (!material || material->GetReceiveShadows()));
                grassPBRShader.setVec4("u_BaseColor", proto.baseColor);
                grassPBRShader.setVec4("u_TipColor", proto.tipColor);
                grassPBRShader.setVec4("u_DryColor", proto.dryColor);
                grassPBRShader.setFloat("u_ColorRandomness", proto.colorRandomness);
                grassPBRShader.setFloat("u_AlbedoTintStrength", proto.albedoTintStrength);
                grassPBRShader.setFloat("u_Translucency", proto.translucency);
                grassPBRShader.setFloat("u_GroundBlend", proto.groundBlend);
                grassPBRShader.setFloat("u_GroundBlendHeight", std::max(0.05f, proto.groundBlendHeight));
                grassPBRShader.setFloat("u_ClumpStrength", proto.clumpStrength);
                if (proto.groundBlend > 0.0f && surfaceReady)
                {
                    glBindSampler(21, 0);
                    glBindTextureUnit(21, gpu.surface.maps[0]);
                }
            }

            DrawGrassPart(*activeShader, slot, part);
        }
    }

    glBindVertexArray(0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
    CleanupGrassCustomSamplers();
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    if (activeShader != &grassPBRShader)
    {
        if (bindGlobals)
            bindGlobals(grassPBRShader);
        else
            grassPBRShader.use();
    }
}

void TerrainCache::RenderGrassDirectionalShadow(
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TerrainComponent& terrain,
    const glm::mat4& lightSpaceMatrix)
{
    const auto& protos = asset.GetGrassPrototypes();
    if (!terrain.drawGrass || protos.empty() || gpu.grassSlots.empty())
        return;

    bool anyShadow = false;
    for (size_t i = 0; i < std::min(protos.size(), gpu.grassSlots.size()); ++i)
    {
        const auto& slot = gpu.grassSlots[i];
        if (protos[i].castShadows && slot.validDispatch &&
            std::any_of(slot.visuals.parts.begin(), slot.visuals.parts.end(),
                [](const auto& part) { return part.castShadows && part.gpuMesh; }))
        {
            anyShadow = true;
            break;
        }
    }
    if (!anyShadow)
        return;

    if (m_FoliageBendUBO)
        m_FoliageBendUBO->Bind();

    Shader& defaultShader = ShaderManager::Get("GrassShadow");
    Shader* activeShader = nullptr;

    size_t count = std::min(protos.size(), gpu.grassSlots.size());
    for (size_t i = 0; i < count; ++i)
    {
        const auto& slot = gpu.grassSlots[i];
        const auto& proto = protos[i];
        if (!proto.castShadows || !slot.validDispatch)
            continue;

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, slot.instanceSSBO);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, slot.indirectBO);
        for (const auto& part : slot.visuals.parts)
        {
            if (!part.castShadows) continue;
            const auto& material = part.materialInstance;
            Shader* customShader = nullptr;
            Ref<ShaderAsset> customShaderAsset;
            std::shared_ptr<GPUShaderSet> customShaderSet;
            if (ResolveCustomGrassVariant(material, 2, customShader, customShaderAsset, customShaderSet))
            {
                if (activeShader != customShader)
                {
                    customShader->use();
                    customShader->setMat4("lightSpaceMatrix", lightSpaceMatrix);
                    activeShader = customShader;
                }
                CullMode cull = customShaderAsset->renderModes.hasCullMode
                    ? customShaderAsset->renderModes.cullMode
                    : material->GetCullMode();
                ApplyGrassCullMode(cull);

                customShader->setFloat("u_Time", m_FrameWindTime);
                customShader->setVec2("UVScale", material->GetUVScale());
                customShader->setVec2("UVOffset", material->GetUVOffset());
                customShader->setBool("u_AlignToNormal", proto.alignToNormal);
                customShader->setFloat("u_MeshHeight", slot.meshHeight);
                customShader->setFloat("u_TiltRandomness", proto.tiltRandomness);
                customShader->setFloat("u_BendStrength", proto.enableBending ? 1.0f : 0.0f);
                customShader->setInt("transparencyMode", static_cast<int>(material->GetTransparencyMode()));
                customShader->setFloat("alphaCutoff", material->GetAlphaCutoff());
                customShader->setVec4("albedoColor", material->GetAlbedoColor());

                bool useAlb = material->UsesAlbedoMap() && material->GetAlbedoTexture();
                customShader->setBool("useAlbedoMap", useAlb);
                if (useAlb)
                {
                    customShader->setInt("albedoMap", 0);
                    Renderer::GetResourceManager().GetOrUploadTexture(material->GetAlbedoTexture()).Bind(0);
                    material->GetSampler().Bind(0);
                }
                else
                {
                    glBindSampler(0, 0);
                    glBindTextureUnit(0, 0);
                }
                BindGrassCustomShaderUniforms(*customShader, *material, *customShaderAsset, *customShaderSet, false);
            }
            else
            {
                if (activeShader != &defaultShader)
                {
                    defaultShader.use();
                    defaultShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
                    activeShader = &defaultShader;
                }
                glDisable(GL_CULL_FACE);
                BindGrassCommonUniforms(defaultShader, proto, terrain, slot, material, m_FrameWindTime);
            }

            DrawGrassPart(*activeShader, slot, part);
        }
    }

    glBindVertexArray(0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
    CleanupGrassCustomSamplers();
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}

static uint32_t ComputeTreeLodIndex(uint32_t lodCount, float normDist, bool shadowPassOnly)
{
    if (lodCount <= 1)
        return 0;
    uint32_t lodIdx = std::min(lodCount - 1, static_cast<uint32_t>(normDist * static_cast<float>(lodCount)));
    if (shadowPassOnly)
        lodIdx = std::min(lodCount - 1, lodIdx + 1);
    return lodIdx;
}

void TerrainCache::CollectVisibleTreeBatches(
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    const glm::vec3& lodOrigin,
    const Frustum& frustum,
    bool shadowPassOnly,
    std::vector<TreeInstanceGPU>& outInstances,
    std::vector<TreeDrawBatch>& outBatches, std::vector<DistantProp>* distant) const
{
    if (distant) distant->clear();
    outInstances.clear();
    outBatches.clear();

    const auto& protos = asset.GetTreePrototypes();
    const auto& allInstances = asset.GetTreeInstances();
    if (protos.empty() || allInstances.empty() || gpu.treeChunks.empty() || gpu.treeProtoCache.size() < protos.size())
        return;

    m_ScratchProtoPartOffset.assign(protos.size(), size_t(-1));
    m_ScratchPartBaseBucket.clear();
    m_ScratchBucketMeta.clear();
    m_ScratchVisibleTrees.clear();

    for (size_t p = 0; p < protos.size(); ++p)
    {
        const auto& pCache = gpu.treeProtoCache[p];
        if (!pCache.valid || pCache.parts.empty())
            continue;
        if (shadowPassOnly && (!protos[p].castShadows || !pCache.anyCastShadows))
            continue;

        const size_t partOffset = m_ScratchPartBaseBucket.size();
        m_ScratchProtoPartOffset[p] = partOffset;
        m_ScratchPartBaseBucket.resize(partOffset + pCache.parts.size(), size_t(-1));

        bool protoHasActivePart = false;
        for (size_t partIdx = 0; partIdx < pCache.parts.size(); ++partIdx)
        {
            const auto& part = pCache.parts[partIdx];
            if (!part.gpuMesh || part.gpuMesh->indexCount == 0)
                continue;
            if (shadowPassOnly && !part.castShadows)
                continue;

            protoHasActivePart = true;
            m_ScratchPartBaseBucket[partOffset + partIdx] = m_ScratchBucketMeta.size();
            const size_t lodCount = std::max<size_t>(1, part.gpuMesh->lods.size());
            for (size_t l = 0; l < lodCount; ++l)
                m_ScratchBucketMeta.push_back({ p, partIdx, static_cast<uint32_t>(l) });
        }

        if (!protoHasActivePart)
        {
            m_ScratchProtoPartOffset[p] = size_t(-1);
            m_ScratchPartBaseBucket.resize(partOffset);
        }
    }
    if (m_ScratchBucketMeta.empty())
        return;

    m_ScratchBucketCounts.assign(m_ScratchBucketMeta.size(), 0u);

    const glm::mat4 terrainWorld = transform.GetWorldMatrix();
    size_t totalVisibleInstances = 0;

    for (const auto& chunk : gpu.treeChunks)
    {
        if (chunk.cachedInstances.empty() || !chunk.localAABB.IsValid())
            continue;

        const AABB chunkWorld = chunk.localAABB.CalculateWorldAABB(terrainWorld);
        if (!frustum.Intersects(chunkWorld))
            continue;

        for (const CachedTreeInstance& ci : chunk.cachedInstances)
        {
            if (ci.prototypeIndex >= protos.size())
                continue;
            const size_t partOffset = m_ScratchProtoPartOffset[ci.prototypeIndex];
            if (partOffset == size_t(-1))
                continue;

            const auto& proto = protos[ci.prototypeIndex];
            const glm::vec3 worldBase = glm::vec3(terrainWorld * glm::vec4(ci.localBase, 1.0f));
            const glm::vec3 delta = worldBase - lodOrigin;
            const float distSq = glm::dot(delta, delta);
            const float maxDist = proto.maxDistance;
            if (distSq > maxDist * maxDist)
                continue;

            const AABB instWorldBox = ci.localAABB.CalculateWorldAABB(terrainWorld);
            if (!frustum.Intersects(instWorldBox))
                continue;

            const float dist = std::sqrt(distSq);
            constexpr float treeLodBias = 1.12f;
            const float normDist = std::min(1.0f, treeLodBias * dist / std::max(1.0f, maxDist));
            float fade = 1.0f;
            if (!shadowPassOnly)
            {
                const float fadeRange = std::max(2.0f, maxDist * 0.12f);
                fade = std::clamp((maxDist - dist) / fadeRange, 0.0f, 1.0f);
                if (distant && proto.impostorDistance > 0.0f && dist > proto.impostorDistance &&
                    Impostors::Ready(proto))
                {
                    float meshFade = Impostors::MeshFade(dist, proto.impostorDistance);
                    distant->push_back({ terrainWorld * ci.localMatrix, ci.prototypeIndex, meshFade * fade, fade });
                    if (meshFade <= 0.0f) continue;
                    fade *= meshFade;
                }
            }

            float blend = 0.0f;
            if (!shadowPassOnly && proto.groundBlend > 0.0f && dist < proto.groundBlendDistance)
                blend = proto.groundBlend * (1.0f - glm::smoothstep(0.75f, 1.0f, dist / proto.groundBlendDistance));
            m_ScratchVisibleTrees.push_back({ &ci, normDist, fade, blend });

            const auto& pCache = gpu.treeProtoCache[ci.prototypeIndex];
            for (size_t partIdx = 0; partIdx < pCache.parts.size(); ++partIdx)
            {
                const size_t baseBucket = m_ScratchPartBaseBucket[partOffset + partIdx];
                if (baseBucket == size_t(-1))
                    continue;

                const auto& part = pCache.parts[partIdx];
                const uint32_t lodIdx = ComputeTreeLodIndex(
                    static_cast<uint32_t>(part.gpuMesh->lods.size()), normDist, shadowPassOnly);
                if (blend > 0.0f)
                    m_ScratchBucketMeta[baseBucket + lodIdx].hasBlend = true;
                ++m_ScratchBucketCounts[baseBucket + lodIdx];
                ++totalVisibleInstances;
            }
        }
    }

    if (totalVisibleInstances == 0) return;

    outInstances.resize(totalVisibleInstances);
    outBatches.reserve(m_ScratchBucketMeta.size());
    m_ScratchBucketWriteCursor.resize(m_ScratchBucketMeta.size());

    uint32_t runningOffset = 0;
    for (size_t b = 0; b < m_ScratchBucketMeta.size(); ++b)
    {
        m_ScratchBucketWriteCursor[b] = runningOffset;
        const uint32_t count = m_ScratchBucketCounts[b];
        if (count == 0)
            continue;

        const TreeBucketMeta& meta = m_ScratchBucketMeta[b];
        const auto& part = gpu.treeProtoCache[meta.protoIndex].parts[meta.partIndex];
        const auto& lods = part.gpuMesh->lods;

        TreeDrawBatch batch;
        batch.protoIndex = meta.protoIndex;
        batch.partIndex = meta.partIndex;
        batch.mesh = part.gpuMesh;
        batch.material = part.materialInstance;
        batch.indexOffset = lods.empty() ? 0 : lods[meta.lodIndex].indexOffset;
        batch.indexCount = lods.empty() ? part.gpuMesh->indexCount : lods[meta.lodIndex].indexCount;
        batch.instanceOffset = runningOffset;
        batch.instanceCount = count;
        if (meta.hasBlend && (part.gpuMesh->lods.size() <= 1 || meta.lodIndex + 1 < part.gpuMesh->lods.size()))
            batch.blend = protos[meta.protoIndex].groundBlendAlbedoOnly ? TreeBlend::Albedo : TreeBlend::Full;

        outBatches.push_back(std::move(batch));
        runningOffset += count;
    }

    if (!shadowPassOnly)
        std::sort(m_ScratchVisibleTrees.begin(), m_ScratchVisibleTrees.end(),
            [](const VisibleTreeRecord& a, const VisibleTreeRecord& b) { return a.normDist < b.normDist; });

    const bool terrainWorldIsIdentity = (terrainWorld == glm::mat4(1.0f));
    for (const VisibleTreeRecord& rec : m_ScratchVisibleTrees)
    {
        const CachedTreeInstance& ci = *rec.instance;
        const size_t partOffset = m_ScratchProtoPartOffset[ci.prototypeIndex];
        const auto& pCache = gpu.treeProtoCache[ci.prototypeIndex];

        glm::mat4 computedWorldMat;
        const glm::mat4* worldInstMat = &ci.localMatrix;
        if (!terrainWorldIsIdentity)
        {
            computedWorldMat = terrainWorld * ci.localMatrix;
            worldInstMat = &computedWorldMat;
        }

        for (size_t partIdx = 0; partIdx < pCache.parts.size(); ++partIdx)
        {
            const size_t baseBucket = m_ScratchPartBaseBucket[partOffset + partIdx];
            if (baseBucket == size_t(-1))
                continue;

            const auto& part = pCache.parts[partIdx];
            const uint32_t lodIdx = ComputeTreeLodIndex(
                static_cast<uint32_t>(part.gpuMesh->lods.size()), rec.normDist, shadowPassOnly);
            const uint32_t dstIdx = m_ScratchBucketWriteCursor[baseBucket + lodIdx]++;

            TreeInstanceGPU& dst = outInstances[dstIdx];
            dst.model = part.isIdentityTransform ? *worldInstMat : (*worldInstMat * part.localTransform);
            const auto& proto = protos[ci.prototypeIndex];
            float weight = rec.blend;
            if (weight > 0.0f && part.gpuMesh->lods.size() > 1)
            {
                const float lastLodStart = 1.0f - 1.0f / static_cast<float>(part.gpuMesh->lods.size());
                weight = std::min(weight, proto.groundBlend *
                    (1.0f - glm::smoothstep(lastLodStart * 0.75f, lastLodStart, rec.normDist)));
            }
            dst.fadePad = glm::vec4(rec.fade, weight, proto.groundBlendHeight, ci.groundCeiling);
        }
    }
}

bool TerrainCache::EnsureCameraTreeBatches(
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    Camera& camera)
{
    const glm::mat4& terrainWorld = transform.GetWorldMatrix();
    const glm::mat4& viewMat = camera.GetViewMatrix();
    const glm::mat4 projection = camera.GetProjectionMatrix();
    const bool hit =
        m_ImpostorRevision == Impostors::Revision() &&
        (m_CachedTreeCamProjection == projection) &&
        (m_CachedTreeCamTerrainUUID == asset.GetUUID()) &&
        (m_CachedTreeCamTreeRev == asset.GetTreeRevision()) &&
        (m_CachedTreeCamHeightRev == asset.GetHeightRevision()) &&
        (m_CachedTreeCamTerrainWorld == terrainWorld) &&
        (m_CachedTreeCamView == viewMat) &&
        (m_CachedTreeCamPos == camera.Position);

    if (!hit)
    {
        CollectVisibleTreeBatches(
            gpu, asset, transform, camera.Position, camera.frustum, false,
            m_CachedTreeCamInstances, m_CachedTreeCamBatches, &m_DistantProps);
        m_ImpostorRevision = Impostors::Revision();
        m_CachedTreeCamProjection = projection;
        if (!m_CachedTreeCamInstances.empty())
            UploadCameraTreeInstancesToSSBO(m_CachedTreeCamInstances);
        m_CachedTreeCamTerrainUUID = asset.GetUUID();
        m_CachedTreeCamTreeRev = asset.GetTreeRevision();
        m_CachedTreeCamHeightRev = asset.GetHeightRevision();
        m_CachedTreeCamTerrainWorld = terrainWorld;
        m_CachedTreeCamView = viewMat;
        m_CachedTreeCamPos = camera.Position;
    }

    return !m_CachedTreeCamBatches.empty();
}

uint32_t TerrainCache::UploadTreeInstancesToSSBO(const std::vector<TreeInstanceGPU>& instances)
{
    if (instances.empty())
        return 0;

    const size_t base = m_TreeSSBOCursor;
    const size_t need = base + instances.size();

    if (m_TreeInstanceSSBO == 0)
        glGenBuffers(1, &m_TreeInstanceSSBO);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_TreeInstanceSSBO);
    if (need > m_TreeInstanceSSBOCapacity)
    {
        m_TreeInstanceSSBOCapacity = std::max(need, m_TreeInstanceSSBOCapacity * 2);
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(m_TreeInstanceSSBOCapacity * sizeof(TreeInstanceGPU)), nullptr, GL_STREAM_DRAW);
    }

    glBufferSubData(
        GL_SHADER_STORAGE_BUFFER,
        static_cast<GLintptr>(base * sizeof(TreeInstanceGPU)),
        static_cast<GLsizeiptr>(instances.size() * sizeof(TreeInstanceGPU)),
        instances.data()
    );
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    m_TreeSSBOCursor = need;
    return static_cast<uint32_t>(base);
}

void TerrainCache::UploadCameraTreeInstancesToSSBO(const std::vector<TreeInstanceGPU>& instances)
{
    if (instances.empty())
        return;

    if (m_CameraTreeInstanceSSBO == 0)
        glGenBuffers(1, &m_CameraTreeInstanceSSBO);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_CameraTreeInstanceSSBO);
    if (instances.size() > m_CameraTreeInstanceSSBOCapacity)
    {
        m_CameraTreeInstanceSSBOCapacity = std::max(instances.size(), m_CameraTreeInstanceSSBOCapacity * 2);
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(m_CameraTreeInstanceSSBOCapacity * sizeof(TreeInstanceGPU)), nullptr, GL_STREAM_DRAW);
    }

    glBufferSubData(
        GL_SHADER_STORAGE_BUFFER,
        0,
        static_cast<GLsizeiptr>(instances.size() * sizeof(TreeInstanceGPU)),
        instances.data()
    );
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

static void ApplyTreeCull(CullMode mode, bool reverse)
{
    if (mode == CullMode::Disabled)
    {
        glDisable(GL_CULL_FACE);
        return;
    }
    glEnable(GL_CULL_FACE);
    const bool back = (mode == CullMode::Back);
    glCullFace((back != reverse) ? GL_BACK : GL_FRONT);
}

static void BindTreePBRMaterial(Shader& treePBRShader, const std::shared_ptr<MaterialInstance>& mat,
    const TerrainComponent& terrain)
{
    const bool useToonShading = mat && mat->GetShadingMode() == ShadingMode::Toon;
    treePBRShader.setBool("useToonShading", useToonShading);

    if (!mat)
    {
        ApplyTreeCull(CullMode::Back, false);
        for (int s = 0; s <= 4; ++s) { glBindTextureUnit(s, 0); glBindSampler(s, 0); }
        glBindTextureUnit(12, 0); glBindSampler(12, 0);
        treePBRShader.setVec2("UVScale", glm::vec2(1.0f));
        treePBRShader.setVec2("UVOffset", glm::vec2(0.0f));
        treePBRShader.setVec4("albedoColor", glm::vec4(0.62f, 0.58f, 0.52f, 1.0f));
        treePBRShader.setFloat("metallicValue", 0.0f);
        treePBRShader.setFloat("roughnessValue", 0.85f);
        treePBRShader.setFloat("aoValue", 1.0f);
        treePBRShader.setFloat("normalScale", 1.0f);
        treePBRShader.setInt("transparencyMode", 0);
        treePBRShader.setFloat("alphaCutoff", 0.5f);
        treePBRShader.setBool("receiveShadows", terrain.receiveShadows);
        treePBRShader.setBool("useAlbedoMap", false);
        treePBRShader.setBool("useNormalMap", false);
        treePBRShader.setBool("useMetallicMap", false);
        treePBRShader.setBool("useRoughnessMap", false);
        treePBRShader.setBool("useAOMap", false);
        treePBRShader.setBool("useARMMap", false);
    }
    else
    {
        ApplyTreeCull(mat->GetCullMode(), false);
        treePBRShader.setVec2("UVScale", mat->GetUVScale());
        treePBRShader.setVec2("UVOffset", mat->GetUVOffset());
        treePBRShader.setVec4("albedoColor", mat->GetAlbedoColor());
        treePBRShader.setFloat("metallicValue", mat->GetMetallic());
        treePBRShader.setFloat("roughnessValue", mat->GetRoughness());
        treePBRShader.setFloat("aoValue", mat->GetAO());
        treePBRShader.setFloat("normalScale", mat->GetNormalScale());
        treePBRShader.setInt("transparencyMode", static_cast<int>(mat->GetTransparencyMode()));
        treePBRShader.setFloat("alphaCutoff", mat->GetAlphaCutoff());
        treePBRShader.setBool("receiveShadows", mat->GetReceiveShadows() && terrain.receiveShadows);

        if (useToonShading)
        {
            treePBRShader.setVec3("toonShadeColor", mat->GetToonShadeColor());
            treePBRShader.setFloat("toonThreshold", mat->GetToonThreshold());
            treePBRShader.setFloat("toonSmoothness", mat->GetToonSmoothness());
            treePBRShader.setFloat("toonSpecularStrength", mat->GetToonSpecularStrength());
            treePBRShader.setVec3("toonRimColor", mat->GetToonRimColor());
            treePBRShader.setFloat("toonRimStrength", mat->GetToonRimStrength());
        }

        const unsigned int samplerID = mat->GetSampler().GetID();
        const GLuint albedoID = ResolveTextureID(mat->UsesAlbedoMap(), mat->GetAlbedoTexture());
        const GLuint normalID = ResolveTextureID(mat->UsesNormalMap(), mat->GetNormalTexture());
        const GLuint metalID  = ResolveTextureID(mat->UsesMetallicMap(), mat->GetMetallicTexture());
        const GLuint roughID  = ResolveTextureID(mat->UsesRoughnessMap(), mat->GetRoughnessTex());
        const GLuint aoID     = ResolveTextureID(mat->UsesAOMap(), mat->GetAOTexture());
        const GLuint armID    = ResolveTextureID(mat->GetUseARMMap(), mat->GetARMTexture());

        glBindTextureUnit(0, albedoID); glBindSampler(0, albedoID != 0 ? samplerID : 0);
        glBindTextureUnit(1, normalID); glBindSampler(1, normalID != 0 ? samplerID : 0);
        glBindTextureUnit(2, metalID);  glBindSampler(2, metalID != 0 ? samplerID : 0);
        glBindTextureUnit(3, roughID);  glBindSampler(3, roughID != 0 ? samplerID : 0);
        glBindTextureUnit(4, aoID);     glBindSampler(4, aoID != 0 ? samplerID : 0);
        glBindTextureUnit(12, armID);   glBindSampler(12, armID != 0 ? samplerID : 0);

        treePBRShader.setBool("useAlbedoMap", albedoID != 0);
        treePBRShader.setBool("useNormalMap", normalID != 0);
        treePBRShader.setBool("useMetallicMap", metalID != 0);
        treePBRShader.setBool("useRoughnessMap", roughID != 0);
        treePBRShader.setBool("useAOMap", aoID != 0);
        treePBRShader.setBool("useARMMap", armID != 0);
    }
}

static void BindTreeMaterialForGeometryOrShadow(
    Shader& shader,
    const std::shared_ptr<MaterialInstance>& mat,
    bool fullGBuffer,
    bool reverseCull,
    bool shadowPass)
{
    if (!mat)
    {
        ApplyTreeCull(CullMode::Back, reverseCull);
        if (shadowPass)
        {
            shader.setInt("transparencyMode", 0);
            shader.setBool("useAlbedoMap", false);
            glBindTextureUnit(0, 0);
            glBindSampler(0, 0);
            return;
        }

        shader.setVec2("UVScale", glm::vec2(1.0f));
        shader.setVec2("UVOffset", glm::vec2(0.0f));
        shader.setInt("transparencyMode", 0);
        shader.setFloat("alphaCutoff", 0.5f);
        shader.setVec4("albedoColor", glm::vec4(0.65f, 0.62f, 0.58f, 1.0f));
        shader.setBool("useAlbedoMap", false);
        glBindTextureUnit(0, 0);
        glBindSampler(0, 0);
        if (fullGBuffer)
        {
            shader.setBool("useRoughnessMap", false);
            shader.setFloat("roughness", 0.85f);
            shader.setBool("useMetallicMap", false);
            shader.setFloat("metallic", 0.0f);
            shader.setBool("useNormalMap", false);
            shader.setFloat("normalScale", 1.0f);
            glBindTextureUnit(1, 0); glBindSampler(1, 0);
            glBindTextureUnit(2, 0); glBindSampler(2, 0);
            glBindTextureUnit(3, 0); glBindSampler(3, 0);
        }
        return;
    }

    ApplyTreeCull(mat->GetCullMode(), reverseCull);
    const unsigned int samplerID = mat->GetSampler().GetID();

    if (shadowPass)
    {
        const TransparencyMode transMode = mat->GetTransparencyMode();
        const bool needsAlphaTest = (transMode != TransparencyMode::Opaque);
        shader.setInt("transparencyMode", needsAlphaTest ? static_cast<int>(transMode) : 0);
        if (needsAlphaTest)
        {
            shader.setVec2("UVScale", mat->GetUVScale());
            shader.setVec2("UVOffset", mat->GetUVOffset());
            shader.setFloat("alphaCutoff", mat->GetAlphaCutoff());
            shader.setVec4("albedoColor", mat->GetAlbedoColor());

            const GLuint albedoID = ResolveTextureID(mat->UsesAlbedoMap(), mat->GetAlbedoTexture());
            glBindTextureUnit(0, albedoID);
            glBindSampler(0, albedoID != 0 ? samplerID : 0);
            shader.setBool("useAlbedoMap", albedoID != 0);
        }
        else
        {
            shader.setBool("useAlbedoMap", false);
            glBindTextureUnit(0, 0);
            glBindSampler(0, 0);
        }
        return;
    }

    shader.setVec2("UVScale", mat->GetUVScale());
    shader.setVec2("UVOffset", mat->GetUVOffset());
    shader.setInt("transparencyMode", static_cast<int>(mat->GetTransparencyMode()));
    shader.setFloat("alphaCutoff", mat->GetAlphaCutoff());
    shader.setVec4("albedoColor", mat->GetAlbedoColor());

    const GLuint albedoID = ResolveTextureID(mat->UsesAlbedoMap(), mat->GetAlbedoTexture());
    GLuint roughID = 0;
    GLuint metalID = 0;
    GLuint normalID = 0;
    if (fullGBuffer)
    {
        roughID = ResolveTextureID(mat->UsesRoughnessMap(), mat->GetRoughnessTex());
        metalID = ResolveTextureID(mat->UsesMetallicMap(), mat->GetMetallicTexture());
        normalID = ResolveTextureID(mat->UsesNormalMap(), mat->GetNormalTexture());
    }

    glBindTextureUnit(0, albedoID);
    glBindSampler(0, albedoID != 0 ? samplerID : 0);
    shader.setBool("useAlbedoMap", albedoID != 0);
    if (fullGBuffer)
    {
        glBindTextureUnit(1, roughID);
        glBindSampler(1, roughID != 0 ? samplerID : 0);
        shader.setBool("useRoughnessMap", roughID != 0);
        shader.setFloat("roughness", mat->GetRoughness());

        glBindTextureUnit(2, metalID);
        glBindSampler(2, metalID != 0 ? samplerID : 0);
        shader.setBool("useMetallicMap", metalID != 0);
        shader.setFloat("metallic", mat->GetMetallic());

        glBindTextureUnit(3, normalID);
        glBindSampler(3, normalID != 0 ? samplerID : 0);
        shader.setBool("useNormalMap", normalID != 0);
        shader.setFloat("normalScale", mat->GetNormalScale());
    }
}

static void UnbindTreeGroundTextures()
{
    for (GLuint unit : { 5u, 18u, 19u, 20u, 21u, 22u })
    {
        glBindTextureUnit(unit, 0);
        glBindSampler(unit, 0);
    }
}

void TerrainCache::RenderTreesGeometry(
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    const TerrainComponent& terrain,
    Camera& camera,
    entt::entity entityID,
    bool needsGBuffer,
    bool overdraw)
{
    if (!terrain.drawTrees || gpu.treeChunks.empty())
        return;

    const bool hasMeshes = EnsureCameraTreeBatches(gpu, asset, transform, camera);
    if (!overdraw)
        for (const auto& prop : m_DistantProps)
            Impostors::Submit(asset.GetTreePrototypes()[prop.prototype], prop.model,
                static_cast<uint32_t>(entityID), prop.meshFade, prop.visibility, terrain.receiveShadows);
    if (!hasMeshes) return;

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, m_CameraTreeInstanceSSBO);
    bool blendGround = false;
    for (bool full : { false, true })
    {
        if (overdraw && full)
            continue;
        auto matches = [&](const TreeDrawBatch& batch) {
            return overdraw || (needsGBuffer && batch.blend == TreeBlend::Full) == full;
        };
        if (std::none_of(m_CachedTreeCamBatches.begin(), m_CachedTreeCamBatches.end(), matches))
            continue;
        Shader& shader = ShaderManager::Get(overdraw ? "TreeInstancedGeometry_Overdraw" : (full ? "TreeInstancedGeometryGround" : "TreeInstancedGeometry"));
        shader.use();
        shader.setUInt("u_EntityID", static_cast<uint32_t>(entityID));
        if (full)
        {
            blendGround = true;
            BindTerrainUniformsAndTextures(shader, gpu, asset, transform, terrain, camera.Position, true, true);
        }

        const MaterialInstance* lastMat = nullptr;
        bool hasBoundMat = false;
        for (const auto& batch : m_CachedTreeCamBatches)
        {
            if (!matches(batch)) continue;
            if (!hasBoundMat || batch.material.get() != lastMat)
            {
                BindTreeMaterialForGeometryOrShadow(shader, batch.material, needsGBuffer, false, false);
                lastMat = batch.material.get();
                hasBoundMat = true;
            }
            shader.setUInt("u_InstanceOffset", batch.instanceOffset);

            batch.mesh->Bind();
            glDrawElementsInstanced(
                GL_TRIANGLES,
                static_cast<GLsizei>(batch.indexCount),
                GL_UNSIGNED_INT,
                reinterpret_cast<const void*>(static_cast<uintptr_t>(batch.indexOffset) * sizeof(unsigned int)),
                static_cast<GLsizei>(batch.instanceCount)
            );
        }
    }

    glBindVertexArray(0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
    for (int s = 0; s < 4; ++s) { glBindTextureUnit(s, 0); glBindSampler(s, 0); }
    if (blendGround)
        UnbindTreeGroundTextures();
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}

void TerrainCache::RenderTreesPBR(
    const std::function<void(Shader&)>& applyGlobals,
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    const TerrainComponent& terrain,
    Camera& camera, RenderStats& stats, bool useDepthPrepass)
{
    if (!terrain.drawTrees || gpu.treeChunks.empty())
        return;

    if (!EnsureCameraTreeBatches(gpu, asset, transform, camera))
        return;

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, m_CameraTreeInstanceSSBO);
    bool blendGround = false;
    for (auto mode : { TreeBlend::Off, TreeBlend::Albedo, TreeBlend::Full })
    {
        auto matches = [mode](const TreeDrawBatch& batch) { return batch.blend == mode; };
        if (std::none_of(m_CachedTreeCamBatches.begin(), m_CachedTreeCamBatches.end(), matches))
            continue;
        const char* program = mode == TreeBlend::Off
            ? (useDepthPrepass ? "TreeInstancedPBR_EarlyZ" : "TreeInstancedPBR")
            : mode == TreeBlend::Albedo
                ? (useDepthPrepass ? "TreeInstancedPBRAlbedo_EarlyZ" : "TreeInstancedPBRAlbedo")
                : (useDepthPrepass ? "TreeInstancedPBRGround_EarlyZ" : "TreeInstancedPBRGround");
        Shader& treePBRShader = ShaderManager::Get(program);
        treePBRShader.use();
        applyGlobals(treePBRShader);
        if (mode != TreeBlend::Off)
        {
            blendGround = true;
            BindTerrainUniformsAndTextures(treePBRShader, gpu, asset, transform, terrain, camera.Position, true, true);
        }

        const MaterialInstance* lastMat = nullptr;
        bool hasBoundMat = false;
        for (const auto& batch : m_CachedTreeCamBatches)
        {
            if (!matches(batch)) continue;
            stats.RecordDraw(batch.indexCount, batch.instanceCount);
            const auto& mat = batch.material;

            if (!hasBoundMat || mat.get() != lastMat)
            {
                BindTreePBRMaterial(treePBRShader, mat, terrain);
                lastMat = mat.get();
                hasBoundMat = true;
            }

            treePBRShader.setUInt("u_InstanceOffset", batch.instanceOffset);
            batch.mesh->Bind();
            glDrawElementsInstanced(
                GL_TRIANGLES,
                static_cast<GLsizei>(batch.indexCount),
                GL_UNSIGNED_INT,
                reinterpret_cast<const void*>(static_cast<uintptr_t>(batch.indexOffset) * sizeof(unsigned int)),
                static_cast<GLsizei>(batch.instanceCount)
            );
        }
    }

    glBindVertexArray(0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
    for (int s = 0; s <= 4; ++s) { glBindTextureUnit(s, 0); glBindSampler(s, 0); }
    glBindTextureUnit(12, 0); glBindSampler(12, 0);
    if (blendGround)
        UnbindTreeGroundTextures();
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}

void TerrainCache::DrawTreeShadowBatches(Shader& shader, uint32_t instanceBase, bool reverseCull,
    const glm::mat4* lightSpaceMatrix)
{
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, m_TreeInstanceSSBO);

    auto draw = [instanceBase](Shader& program, const TreeDrawBatch& batch)
    {
        program.setUInt("u_InstanceOffset", instanceBase + batch.instanceOffset);
        batch.mesh->Bind();
        glDrawElementsInstanced(
            GL_TRIANGLES,
            static_cast<GLsizei>(batch.indexCount),
            GL_UNSIGNED_INT,
            reinterpret_cast<const void*>(static_cast<uintptr_t>(batch.indexOffset) * sizeof(unsigned int)),
            static_cast<GLsizei>(batch.instanceCount)
        );
    };

    auto opaque = [](const TreeDrawBatch& batch) {
        return !batch.material || batch.material->GetTransparencyMode() == TransparencyMode::Opaque;
    };
    if (lightSpaceMatrix)
    {
        Shader* depth = nullptr;
        for (const auto& batch : m_ScratchTreeBatches)
        {
            if (!opaque(batch)) continue;
            if (!depth)
            {
                depth = &ShaderManager::Get("TreeInstancedShadowOpaque");
                depth->use();
                depth->setMat4("lightSpaceMatrix", *lightSpaceMatrix);
            }
            ApplyTreeCull(batch.material ? batch.material->GetCullMode() : CullMode::Back, reverseCull);
            draw(*depth, batch);
        }
    }

    const MaterialInstance* lastMat = nullptr;
    bool hasBoundMat = false;
    for (const auto& batch : m_ScratchTreeBatches)
    {
        if (lightSpaceMatrix && opaque(batch)) continue;
        if (!hasBoundMat && lightSpaceMatrix)
        {
            shader.use();
            shader.setMat4("lightSpaceMatrix", *lightSpaceMatrix);
        }
        if (!hasBoundMat || batch.material.get() != lastMat)
        {
            BindTreeMaterialForGeometryOrShadow(shader, batch.material, false, reverseCull, true);
            lastMat = batch.material.get();
            hasBoundMat = true;
        }
        draw(shader, batch);
    }

    glBindVertexArray(0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
    glBindTextureUnit(0, 0);
    glBindSampler(0, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}

void TerrainCache::RenderTreesDirectionalOrSpotShadow(
    const TerrainGPUData& gpu,
    const TerrainAsset& asset,
    const TransformComponent& transform,
    const TerrainComponent& terrain,
    const glm::vec3& lodOrigin,
    const Frustum& lightFrustum,
    const glm::mat4& lightSpaceMatrix,
    bool reverseCull)
{
    if (!terrain.drawTrees || !terrain.castShadows || gpu.treeChunks.empty())
        return;

    CollectVisibleTreeBatches(gpu, asset, transform, lodOrigin, lightFrustum, true, m_ScratchTreeInstances, m_ScratchTreeBatches);
    if (m_ScratchTreeBatches.empty())
        return;

    const uint32_t instanceBase = UploadTreeInstancesToSSBO(m_ScratchTreeInstances);

    Shader& shader = ShaderManager::Get("TreeInstancedShadow");
    DrawTreeShadowBatches(shader, instanceBase, reverseCull, &lightSpaceMatrix);
}

void TerrainCache::RenderTreesPointShadow(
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
    bool reverseCull)
{
    if (!terrain.drawTrees || !terrain.castShadows || gpu.treeChunks.empty())
        return;

    CollectVisibleTreeBatches(gpu, asset, transform, lightPos, faceFrustum, true, m_ScratchTreeInstances, m_ScratchTreeBatches);
    if (m_ScratchTreeBatches.empty())
        return;

    const uint32_t instanceBase = UploadTreeInstancesToSSBO(m_ScratchTreeInstances);

    Shader& shader = ShaderManager::Get("TreeInstancedPointShadow");
    shader.use();
    shader.setMat4("shadowMatrix", shadowMatrix);
    shader.setInt("baseLayer", baseLayer);
    shader.setInt("currentFace", currentFace);
    shader.setVec3("lightPos", lightPos);
    shader.setFloat("far_plane", farPlane);
    DrawTreeShadowBatches(shader, instanceBase, reverseCull);
}

}
