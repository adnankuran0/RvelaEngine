#pragma once
#include "Core/Ref.h"
#include "Asset/AssetUUID.h"
#include "Asset/Types/TextureAsset.h"
#include "Asset/Types/MeshAsset.h"
#include "Asset/Types/SkeletalMeshAsset.h"
#include "Asset/Types/ShaderAsset.h"
#include "Renderer/Texture.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUShaderSet.h"
#include "Renderer/GPUMaterial.h"
#include "Renderer/MaterialInstance.h"
#include "tsl/robin_map.h"
#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_set>

namespace rv {

class GPUResourceManager
{
public:
    GPUResourceManager() = default;
    ~GPUResourceManager();

    GPUResourceManager(const GPUResourceManager&) = delete;
    GPUResourceManager& operator=(const GPUResourceManager&) = delete;

    void Init();
    void Shutdown();

    // Must be called once per frame on the main/render thread
    void ProcessUploadQueue(uint32_t maxUploads = 8, double maxTimeMs = 2.0);

    void SetTextureCapacity(size_t capacity) { m_TextureCapacity = capacity; }
    void SetMeshCapacity(size_t capacity) { m_MeshCapacity = capacity; }

    Texture& GetOrUploadTexture(const Ref<TextureAsset>& asset);
    Texture& GetTextureOrRequestAsync(const AssetUUID& uuid);
    Texture& GetFallbackTexture();
    Texture& GetWhiteTexture();

    std::shared_ptr<GPUMesh> GetOrUploadMesh(const Ref<MeshAsset>& asset);
    std::shared_ptr<GPUMesh> GetOrUploadSkeletalMesh(const Ref<SkeletalMeshAsset>& asset);
    std::shared_ptr<GPUMesh> GetFallbackMesh();

    std::shared_ptr<GPUShaderSet> GetOrCompileShader(const Ref<ShaderAsset>& asset);
    std::shared_ptr<GPUMaterial> GetOrCompileMaterial(const MaterialInstance& instance, uint64_t instanceKey);

    void RemoveTexture(const AssetUUID& uuid);
    void RemoveMesh(const AssetUUID& uuid);
    void RemoveShader(const AssetUUID& uuid);
    void RemoveAsset(const AssetUUID& uuid);

    void Clear();

    size_t GetTextureCount() const { return m_Textures.size(); }
    size_t GetMeshCount() const { return m_Meshes.size(); }
    size_t GetShaderCount() const { return m_Shaders.size(); }

private:
    void QueueInvalidation(const AssetUUID& uuid);
    void QueueUploadTask(std::function<void()> task);

    void MoveTextureToFront(const AssetUUID& uuid);
    void EvictTextureLRU();
    void MoveMeshToFront(const AssetUUID& uuid);
    void EvictMeshLRU();

    uint64_t m_AssetEventHandle = 0;
    uint32_t m_NextMaterialSortId = 1;

    size_t m_TextureCapacity = 512;
    size_t m_MeshCapacity = 512;

    tsl::robin_map<AssetUUID, Texture> m_Textures;
    std::list<AssetUUID> m_TextureLRU;
    tsl::robin_map<AssetUUID, std::list<AssetUUID>::iterator> m_TextureLRUPos;

    tsl::robin_map<AssetUUID, std::shared_ptr<GPUMesh>> m_Meshes;
    std::list<AssetUUID> m_MeshLRU;
    tsl::robin_map<AssetUUID, std::list<AssetUUID>::iterator> m_MeshLRUPos;

    tsl::robin_map<AssetUUID, std::shared_ptr<GPUShaderSet>> m_Shaders;
    tsl::robin_map<uint64_t, std::shared_ptr<GPUMaterial>> m_Materials;

    std::unique_ptr<Texture> m_FallbackTexture;
    std::unique_ptr<Texture> m_WhiteTexture;
    std::shared_ptr<GPUMesh> m_FallbackMesh;

    std::mutex m_QueueMutex;
    std::deque<std::function<void()>> m_UploadQueue;
    std::vector<AssetUUID> m_InvalidationQueue;
    std::unordered_set<AssetUUID> m_InFlightTextureRequests;
};

}
