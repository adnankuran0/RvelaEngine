#include "rvelapch.h"
#include "MeshCache.h"
#include "Renderer.h"

using namespace rv;

void MeshCache::SetCapacity(size_t capacity)
{
    Renderer::GetResourceManager().SetMeshCapacity(capacity);
}

std::shared_ptr<GPUMesh> MeshCache::GetOrCreate(const Ref<MeshAsset>& asset)
{
    return Renderer::GetResourceManager().GetOrUploadMesh(asset);
}

std::shared_ptr<GPUMesh> MeshCache::GetOrCreate(const Ref<SkeletalMeshAsset>& asset)
{
    return Renderer::GetResourceManager().GetOrUploadSkeletalMesh(asset);
}

std::shared_ptr<GPUMesh> MeshCache::GetFallback()
{
    return Renderer::GetResourceManager().GetFallbackMesh();
}

void MeshCache::Remove(const AssetUUID& uuid)
{
    Renderer::GetResourceManager().RemoveMesh(uuid);
}

void MeshCache::Clear()
{
    Renderer::GetResourceManager().Clear();
}

size_t MeshCache::GetSize() const
{
    return Renderer::GetResourceManager().GetMeshCount();
}

size_t MeshCache::GetCapacity() const
{
    return 512;
}
