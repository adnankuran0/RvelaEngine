#include "rvelapch.h"
#include "GPUResourceManager.h"
#include "Asset/Types/TextureAsset.h"
#include "Asset/Types/MeshAsset.h"
#include "Asset/Types/SkeletalMeshAsset.h"
#include "Asset/Types/ShaderAsset.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUShaderSet.h"
#include "Renderer/GPUMaterial.h"
#include "Renderer/MaterialInstance.h"
#include "Asset/AssetManager.h"
#include "Renderer/TerrainCache.h"
#include "Core/Log.h"
#include "Core/Project.h"
#include "Core/ProjectManager.h"
#include <chrono>
#include <cmath>

using namespace rv;

GPUMesh::~GPUMesh()
{
    ReleaseMorphBuffers();
}

void GPUMesh::ReleaseMorphBuffers()
{
    if (morphOffsetsSSBO != 0)
    {
        glDeleteBuffers(1, &morphOffsetsSSBO);
        morphOffsetsSSBO = 0;
    }
    if (morphDeltasSSBO != 0)
    {
        glDeleteBuffers(1, &morphDeltasSSBO);
        morphDeltasSSBO = 0;
    }
}

static_assert(sizeof(SkeletalVertex) == 76, "SkeletalVertex must be 76 bytes (19 uints) to match blendshapeMorph.glsl");

GPUResourceManager::GPUResourceManager() = default;

GPUResourceManager::~GPUResourceManager()
{
    Shutdown();
}

void GPUResourceManager::Init()
{
    if (m_AssetEventHandle == 0)
    {
        m_AssetEventHandle = AssetManager::Get().Subscribe([this](const AssetUUID& uuid, AssetEventType type) {
            if (type == AssetEventType::Reloaded || type == AssetEventType::Unloaded)
            {
                QueueInvalidation(uuid);
            }
        });
    }
}

void GPUResourceManager::Shutdown()
{
    if (m_AssetEventHandle != 0)
    {
        AssetManager::Get().Unsubscribe(m_AssetEventHandle);
        m_AssetEventHandle = 0;
    }

    Clear();
    m_FallbackTexture.reset();
    m_WhiteTexture.reset();
    m_FallbackMesh.reset();
}

void GPUResourceManager::QueueInvalidation(const AssetUUID& uuid)
{
    std::lock_guard<std::mutex> lock(m_QueueMutex);
    m_InvalidationQueue.push_back(uuid);
}

void GPUResourceManager::QueueUploadTask(std::function<void()> task)
{
    std::lock_guard<std::mutex> lock(m_QueueMutex);
    m_UploadQueue.push_back(std::move(task));
}

void GPUResourceManager::ProcessUploadQueue(uint32_t maxUploads, double maxTimeMs)
{
    std::vector<AssetUUID> invalidations;
    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        invalidations.swap(m_InvalidationQueue);
    }

    for (const auto& uuid : invalidations)
    {
        RemoveAsset(uuid);
        TerrainCache::Get().InvalidateAsset(uuid);
    }

    using Clock = std::chrono::steady_clock;
    auto startTime = Clock::now();
    uint32_t processed = 0;

    while (processed < maxUploads)
    {
        std::function<void()> task;
        {
            std::lock_guard<std::mutex> lock(m_QueueMutex);
            if (m_UploadQueue.empty())
                break;
            task = std::move(m_UploadQueue.front());
            m_UploadQueue.pop_front();
        }

        if (task)
            task();

        ++processed;
        double elapsedMs = std::chrono::duration<double, std::milli>(Clock::now() - startTime).count();
        if (elapsedMs >= maxTimeMs)
            break;
    }
}

Texture& GPUResourceManager::GetFallbackTexture()
{
    if (!m_FallbackTexture)
    {
        uint8_t pixels[4] = { 255, 0, 255, 255 };
        m_FallbackTexture = std::make_unique<Texture>();
        m_FallbackTexture->GenerateFromMemory(pixels, 1, 1, TextureFormat::RGBA8, false);
    }
    return *m_FallbackTexture;
}

Texture& GPUResourceManager::GetWhiteTexture()
{
    if (!m_WhiteTexture)
    {
        uint8_t pixels[4] = { 255, 255, 255, 255 };
        m_WhiteTexture = std::make_unique<Texture>();
        m_WhiteTexture->GenerateFromMemory(pixels, 1, 1, TextureFormat::RGBA8, false);
    }
    return *m_WhiteTexture;
}

std::shared_ptr<GPUMesh> GPUResourceManager::GetFallbackMesh()
{
    if (!m_FallbackMesh)
        m_FallbackMesh = std::make_shared<GPUMesh>();
    return m_FallbackMesh;
}

Texture& GPUResourceManager::GetOrUploadTexture(const Ref<TextureAsset>& asset)
{
    if (!asset)
        return GetFallbackTexture();

    const AssetUUID uuid = asset->GetUUID();
    auto it = m_Textures.find(uuid);
    if (it != m_Textures.end())
    {
        MoveTextureToFront(uuid);
        return it.value();
    }

    if (!asset->HasCPUData())
    {
        if (!AssetManager::Get().ReloadTextureCPUData(asset) || !asset->HasCPUData())
            return GetFallbackTexture();
    }

    if (m_Textures.size() >= m_TextureCapacity)
        EvictTextureLRU();

    Texture tex;
    tex.GenerateFromAsset(asset);
    asset->ReleaseCPUData();

    m_TextureLRU.push_front(uuid);
    m_TextureLRUPos[uuid] = m_TextureLRU.begin();
    m_Textures.emplace(uuid, std::move(tex));

    return m_Textures.find(uuid).value();
}

Texture& GPUResourceManager::GetTextureOrRequestAsync(const AssetUUID& uuid)
{
    if (!uuid.IsValid())
        return GetFallbackTexture();

    auto it = m_Textures.find(uuid);
    if (it != m_Textures.end())
    {
        MoveTextureToFront(uuid);
        return it.value();
    }

    if (auto loaded = AssetManager::Get().GetAssetIfLoaded<TextureAsset>(uuid))
    {
        return GetOrUploadTexture(loaded);
    }

    bool shouldRequest = false;
    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        if (m_InFlightTextureRequests.insert(uuid).second)
            shouldRequest = true;
    }

    if (shouldRequest)
    {
        AssetManager::Get().LoadAssetAsync<TextureAsset>(uuid, [this, uuid](Ref<TextureAsset> loadedTex) {
            QueueUploadTask([this, uuid, loadedTex]() {
                {
                    std::lock_guard<std::mutex> lock(m_QueueMutex);
                    m_InFlightTextureRequests.erase(uuid);
                }
                if (loadedTex)
                    GetOrUploadTexture(loadedTex);
            });
        });
    }

    return GetFallbackTexture();
}

std::shared_ptr<GPUMesh> GPUResourceManager::GetOrUploadMesh(const Ref<MeshAsset>& asset)
{
    if (!asset || !asset->IsValid())
        return GetFallbackMesh();

    const AssetUUID uuid = asset->GetUUID();
    auto it = m_Meshes.find(uuid);
    if (it != m_Meshes.end())
    {
        MoveMeshToFront(uuid);
        return it.value();
    }

    if (m_Meshes.size() >= m_MeshCapacity)
        EvictMeshLRU();

    auto gpuMesh = std::make_shared<GPUMesh>();

    std::vector<float> packedVertices;
    PackVertices(asset->GetVertices(), packedVertices);

    gpuMesh->indexCount = asset->GetIndexCount(0);
    gpuMesh->localAABB = asset->GetAABB();

    gpuMesh->lods.clear();
    if (asset->GetLODCount() > 0)
    {
        gpuMesh->lods.reserve(asset->GetLODCount());
        for (const auto& l : asset->GetLODs())
        {
            GPULOD glod;
            glod.indexOffset = l.indexOffset;
            glod.indexCount = l.indexCount;
            glod.screenRatio = l.screenRatio;
            glod.lodError = l.lodError;
            gpuMesh->lods.push_back(glod);
        }
    }
    else
    {
        GPULOD glod;
        glod.indexOffset = 0;
        glod.indexCount = gpuMesh->indexCount;
        glod.screenRatio = 0.5f;
        glod.lodError = 0.0f;
        gpuMesh->lods.push_back(glod);
    }

    gpuMesh->VAO.Init();
    gpuMesh->VAO.Bind();

    gpuMesh->VBO.Init(packedVertices.data(), packedVertices.size() * sizeof(float));
    gpuMesh->VBO.Bind();

    gpuMesh->layout = BufferLayout();
    gpuMesh->layout.BindVertexBuffer(gpuMesh->VBO.getID());
    gpuMesh->layout.Push<float>(3);
    gpuMesh->layout.Push<float>(3);
    gpuMesh->layout.Push<float>(3);
    gpuMesh->layout.Push<float>(2);

    gpuMesh->VAO.SetBufferLayout(gpuMesh->layout);

    gpuMesh->EBO.Init(asset->GetAllIndices().data(), asset->GetAllIndices().size() * sizeof(unsigned int));
    gpuMesh->EBO.Bind();

    gpuMesh->VAO.Unbind();

    m_MeshLRU.push_front(uuid);
    m_MeshLRUPos[uuid] = m_MeshLRU.begin();
    m_Meshes.emplace(uuid, gpuMesh);

    return gpuMesh;
}

std::shared_ptr<GPUMesh> GPUResourceManager::GetOrUploadSkeletalMesh(const Ref<SkeletalMeshAsset>& asset)
{
    if (!asset || !asset->IsValid())
        return GetFallbackMesh();

    const AssetUUID uuid = asset->GetUUID();
    auto it = m_Meshes.find(uuid);
    if (it != m_Meshes.end())
    {
        MoveMeshToFront(uuid);
        return it.value();
    }

    if (m_Meshes.size() >= m_MeshCapacity)
        EvictMeshLRU();

    auto gpuMesh = std::make_shared<GPUMesh>();
    auto vertices = asset->GetVertices();
    gpuMesh->indexCount = static_cast<unsigned int>(asset->GetIndices().size());
    gpuMesh->localAABB = asset->GetAABB();

    gpuMesh->lods.clear();
    GPULOD glod;
    glod.indexOffset = 0;
    glod.indexCount = gpuMesh->indexCount;
    glod.screenRatio = 0.5f;
    glod.lodError = 0.0f;
    gpuMesh->lods.push_back(glod);

    gpuMesh->VAO.Init();
    gpuMesh->VAO.Bind();

    gpuMesh->VBO.Init(vertices.data(), vertices.size() * sizeof(SkeletalVertex));
    gpuMesh->VBO.Bind();

    gpuMesh->layout = BufferLayout();
    gpuMesh->layout.BindVertexBuffer(gpuMesh->VBO.getID());
    gpuMesh->layout.Push<float>(3);
    gpuMesh->layout.Push<float>(3);
    gpuMesh->layout.Push<float>(3);
    gpuMesh->layout.Push<float>(2);
    gpuMesh->layout.Push<uint32_t>(4);
    gpuMesh->layout.Push<float>(4);

    gpuMesh->VAO.SetBufferLayout(gpuMesh->layout);

    gpuMesh->EBO.Init(asset->GetIndices().data(), asset->GetIndices().size() * sizeof(unsigned int));
    gpuMesh->EBO.Bind();

    gpuMesh->VAO.Unbind();

    gpuMesh->vertexCount = asset->GetVertexCount();
    gpuMesh->blendShapeCount = asset->GetBlendShapeCount();

    if (asset->HasBlendShapes())
    {
        const uint32_t vCount = asset->GetVertexCount();
        const auto& blendShapes = asset->GetBlendShapes();

        std::vector<uint32_t> counts(vCount, 0);
        for (const auto& shape : blendShapes)
        {
            for (const auto& delta : shape.deltas)
            {
                if (delta.vertexIndex < vCount)
                    ++counts[delta.vertexIndex];
            }
        }

        std::vector<uint32_t> offsets(static_cast<size_t>(vCount) + 1, 0);
        for (uint32_t v = 0; v < vCount; ++v)
            offsets[v + 1] = offsets[v] + counts[v];

        const uint32_t totalDeltas = offsets[vCount];
        std::vector<GPUMorphDelta> flatDeltas(totalDeltas);
        std::vector<uint32_t> writeCursor = offsets;

        for (uint32_t s = 0; s < static_cast<uint32_t>(blendShapes.size()); ++s)
        {
            for (const auto& delta : blendShapes[s].deltas)
            {
                if (delta.vertexIndex >= vCount)
                    continue;
                uint32_t dst = writeCursor[delta.vertexIndex]++;
                GPUMorphDelta gpuDelta{};
                gpuDelta.shapeIndex = s;
                gpuDelta.dx = delta.deltaPosition.x;
                gpuDelta.dy = delta.deltaPosition.y;
                gpuDelta.dz = delta.deltaPosition.z;
                gpuDelta.nx = delta.deltaNormal.x;
                gpuDelta.ny = delta.deltaNormal.y;
                gpuDelta.nz = delta.deltaNormal.z;
                gpuDelta.pad = 0;
                flatDeltas[dst] = gpuDelta;
            }
        }

        glGenBuffers(1, &gpuMesh->morphOffsetsSSBO);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, gpuMesh->morphOffsetsSSBO);
        glBufferData(GL_SHADER_STORAGE_BUFFER, offsets.size() * sizeof(uint32_t), offsets.data(), GL_STATIC_DRAW);

        glGenBuffers(1, &gpuMesh->morphDeltasSSBO);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, gpuMesh->morphDeltasSSBO);
        if (!flatDeltas.empty())
        {
            glBufferData(GL_SHADER_STORAGE_BUFFER, flatDeltas.size() * sizeof(GPUMorphDelta), flatDeltas.data(), GL_STATIC_DRAW);
        }
        else
        {
            GPUMorphDelta dummy{};
            glBufferData(GL_SHADER_STORAGE_BUFFER, sizeof(GPUMorphDelta), &dummy, GL_STATIC_DRAW);
        }
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }

    m_MeshLRU.push_front(uuid);
    m_MeshLRUPos[uuid] = m_MeshLRU.begin();
    m_Meshes.emplace(uuid, gpuMesh);

    return gpuMesh;
}

std::shared_ptr<GPUShaderSet> GPUResourceManager::GetOrCompileShader(const Ref<ShaderAsset>& asset)
{
    if (!asset)
        return nullptr;

    const AssetUUID uuid = asset->GetUUID();
    auto it = m_Shaders.find(uuid);
    if (it != m_Shaders.end())
    {
        if (it.value()->compiledVersion == asset->GetVersion())
            return it.value();

        it.value()->CompileFromAsset(*asset);
        return it.value();
    }

    auto shaderSet = std::make_shared<GPUShaderSet>();
    shaderSet->CompileFromAsset(*asset);
    m_Shaders.emplace(uuid, shaderSet);
    return shaderSet;
}

static uint64_t ComputeProjectSamplerHash()
{
    auto activeProj = ProjectManager::GetActiveProject();
    if (!activeProj)
        return 0;

    const auto& s = activeProj->GetSettings();
    uint64_t h = static_cast<uint64_t>(s.defaultTextureFilter);
    h |= (static_cast<uint64_t>(s.defaultTextureWrap) << 8);
    h |= (static_cast<uint64_t>(s.defaultAnisotropy) << 16);
    int32_t biasQ = static_cast<int32_t>(std::lround(s.textureMipBias * 100.0f));
    h ^= (static_cast<uint64_t>(static_cast<uint32_t>(biasQ)) << 24);
    return h;
}

std::shared_ptr<GPUMaterial> GPUResourceManager::GetOrCompileMaterial(const MaterialInstance& instance, uint64_t instanceKey)
{
    const uint64_t rev = instance.GetRevision();
    const uint64_t samplerHash = ComputeProjectSamplerHash();
    auto it = m_Materials.find(instanceKey);
    if (it != m_Materials.end() && it.value()->revision == rev)
    {
        auto& mat = it.value();
        if (mat->samplerSettingsHash != samplerHash)
        {
            mat->samplerID = instance.GetSampler().GetID();
            mat->samplerSettingsHash = samplerHash;
        }
        if (mat->customShaderSet)
        {
            if (auto shaderAsset = instance.GetCustomShaderAsset())
            {
                if (mat->customShaderSet->compiledVersion != shaderAsset->GetVersion())
                    mat->customShaderSet = GetOrCompileShader(shaderAsset);
            }
        }
        return mat;
    }

    std::shared_ptr<GPUMaterial> mat;
    if (it != m_Materials.end())
    {
        mat = it.value();
    }
    else
    {
        mat = std::make_shared<GPUMaterial>();
        mat->sortId = m_NextMaterialSortId++;
        m_Materials.emplace(instanceKey, mat);
    }

    mat->revision = rev;
    mat->data = instance.ResolveMaterialData();

    auto resolveTex = [&](const Ref<TextureAsset>& texAsset, bool enabled, bool& outUses) -> GLuint {
        if (enabled && texAsset)
        {
            outUses = true;
            return GetOrUploadTexture(texAsset).GetID();
        }
        outUses = false;
        return GetWhiteTexture().GetID();
    };

    mat->albedoTexID = resolveTex(instance.GetAlbedoTexture(), instance.UsesAlbedoMap(), mat->usesAlbedoMap);
    mat->normalTexID = resolveTex(instance.GetNormalTexture(), instance.UsesNormalMap(), mat->usesNormalMap);
    mat->metallicTexID = resolveTex(instance.GetMetallicTexture(), instance.UsesMetallicMap(), mat->usesMetallicMap);
    mat->roughnessTexID = resolveTex(instance.GetRoughnessTex(), instance.UsesRoughnessMap(), mat->usesRoughnessMap);
    mat->aoTexID = resolveTex(instance.GetAOTexture(), instance.UsesAOMap(), mat->usesAOMap);
    mat->heightTexID = resolveTex(instance.GetHeightTexture(), instance.UsesHeightMap(), mat->usesHeightMap);
    mat->armTexID = resolveTex(instance.GetARMTexture(), instance.UsesARMMap(), mat->usesARMMap);
    mat->emissiveTexID = resolveTex(instance.GetEmissiveTexture(), instance.UsesEmissiveMap(), mat->usesEmissiveMap);
    mat->subsurfScatterTexID = resolveTex(instance.GetSubsurfScatterTexture(), instance.UsesSubsurfScatterMap(), mat->usesSubsurfScatterMap);

    mat->samplerID = instance.GetSampler().GetID();
    mat->samplerSettingsHash = samplerHash;

    mat->customTextureIDs.clear();
    if (auto shaderAsset = instance.GetCustomShaderAsset())
    {
        mat->customShaderAsset = shaderAsset;
        mat->customShaderSet = GetOrCompileShader(shaderAsset);
        for (const auto& uDef : shaderAsset->uniforms)
        {
            if (uDef.type != ShaderUniformType::Texture2D || uDef.engineTexture != EngineTextureType::None)
                continue;
            AssetUUID texUUID = uDef.textureUUID;
            if (auto itU = mat->data.customUniforms.find(uDef.name); itU != mat->data.customUniforms.end())
                texUUID = itU->second.textureUUID;

            GLuint texID = GetWhiteTexture().GetID();
            if (texUUID.IsValid())
            {
                if (auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(texUUID))
                    texID = GetOrUploadTexture(texAsset).GetID();
            }
            mat->customTextureIDs[uDef.name] = texID;
        }
    }
    else
    {
        mat->customShaderAsset.Reset();
        mat->customShaderSet.reset();
    }

    mat->PackUBOData();
    return mat;
}

void GPUResourceManager::RemoveTexture(const AssetUUID& uuid)
{
    auto it = m_Textures.find(uuid);
    if (it == m_Textures.end()) return;

    auto posIt = m_TextureLRUPos.find(uuid);
    if (posIt != m_TextureLRUPos.end())
    {
        m_TextureLRU.erase(posIt->second);
        m_TextureLRUPos.erase(posIt);
    }
    m_Textures.erase(it);
}

void GPUResourceManager::RemoveMesh(const AssetUUID& uuid)
{
    auto it = m_Meshes.find(uuid);
    if (it == m_Meshes.end()) return;

    auto posIt = m_MeshLRUPos.find(uuid);
    if (posIt != m_MeshLRUPos.end())
    {
        m_MeshLRU.erase(posIt->second);
        m_MeshLRUPos.erase(posIt);
    }
    m_Meshes.erase(it);
}

void GPUResourceManager::RemoveShader(const AssetUUID& uuid)
{
    m_Shaders.erase(uuid);
}

void GPUResourceManager::RemoveAsset(const AssetUUID& uuid)
{
    RemoveTexture(uuid);
    RemoveMesh(uuid);
    RemoveShader(uuid);
    m_Materials.clear();
}

void GPUResourceManager::Clear()
{
    m_Textures.clear();
    m_TextureLRU.clear();
    m_TextureLRUPos.clear();

    m_Meshes.clear();
    m_MeshLRU.clear();
    m_MeshLRUPos.clear();

    m_Shaders.clear();
    m_Materials.clear();

    std::lock_guard<std::mutex> lock(m_QueueMutex);
    m_UploadQueue.clear();
    m_InvalidationQueue.clear();
    m_InFlightTextureRequests.clear();
}

void GPUResourceManager::MoveTextureToFront(const AssetUUID& uuid)
{
    auto posIt = m_TextureLRUPos.find(uuid);
    if (posIt == m_TextureLRUPos.end()) return;
    m_TextureLRU.splice(m_TextureLRU.begin(), m_TextureLRU, posIt->second);
    m_TextureLRUPos[uuid] = m_TextureLRU.begin();
}

void GPUResourceManager::EvictTextureLRU()
{
    if (m_TextureLRU.empty()) return;
    AssetUUID lruUUID = m_TextureLRU.back();
    m_TextureLRU.pop_back();
    m_TextureLRUPos.erase(lruUUID);
    m_Textures.erase(lruUUID);
}

void GPUResourceManager::MoveMeshToFront(const AssetUUID& uuid)
{
    auto posIt = m_MeshLRUPos.find(uuid);
    if (posIt == m_MeshLRUPos.end()) return;
    m_MeshLRU.splice(m_MeshLRU.begin(), m_MeshLRU, posIt->second);
    m_MeshLRUPos[uuid] = m_MeshLRU.begin();
}

void GPUResourceManager::EvictMeshLRU()
{
    if (m_MeshLRU.empty()) return;
    AssetUUID lruUUID = m_MeshLRU.back();
    m_MeshLRU.pop_back();
    m_MeshLRUPos.erase(lruUUID);
    m_Meshes.erase(lruUUID);
}
