#pragma once
#include "GPUMesh.h"
#include "Core/Ref.h"
#include "Asset/AssetUUID.h"
#include "Asset/Types/MeshAsset.h"
#include "Asset/Types/SkeletalMeshAsset.h"
#include <memory>

namespace rv {

// Thin compatibility facade forwarding to Renderer::GetResourceManager()
class MeshCache
{
public:
    static MeshCache& Get()
    {
        static MeshCache instance;
        return instance;
    }

    void SetCapacity(size_t capacity);
    std::shared_ptr<GPUMesh> GetOrCreate(const Ref<MeshAsset>& asset);
    std::shared_ptr<GPUMesh> GetOrCreate(const Ref<SkeletalMeshAsset>& asset);
    std::shared_ptr<GPUMesh> GetFallback();
    void Remove(const AssetUUID& uuid);
    void Clear();
    size_t GetSize() const;
    size_t GetCapacity() const;

private:
    MeshCache() = default;
};

}
