#include "rvelapch.h"
#include "SkeletalMeshLoader.h"
#include "Asset/Types/SkeletalMeshAsset.h"
#include "Asset/CacheTypes/SkeletalMeshCacheHeader.h"
#include "Core/Log.h"
#include "Asset/AssetMeta.h"
#include <fstream>
#include <cstring>

namespace rv {

Ref<Asset> SkeletalMeshLoader::LoadFromMemory(const uint8_t* data, size_t size, const AssetMeta& meta)
{
    if (!data || size < sizeof(SkeletalMeshCacheHeader))
    {
        LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Buffer too small");
        return nullptr;
    }

    size_t offset = 0;
    SkeletalMeshCacheHeader header{};
    std::memcpy(&header, data + offset, sizeof(header));
    offset += sizeof(header);

    if (header.magic != MAGIC_SKMESH)
    {
        LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Invalid magic");
        return nullptr;
    }

    if (header.version != 1 && header.version != SKMESH_CACHE_VERSION)
    {
        LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Version mismatch (got {}, expected {})",
            header.version, SKMESH_CACHE_VERSION);
        return nullptr;
    }

    if (header.vertexCount == 0 || header.indexCount == 0)
    {
        LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Empty skeletal mesh");
        return nullptr;
    }

    if (offset + sizeof(AABB) + sizeof(uint32_t) > size)
    {
        LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Incomplete AABB/Name length");
        return nullptr;
    }

    AABB aabb;
    std::memcpy(&aabb, data + offset, sizeof(AABB));
    offset += sizeof(AABB);

    uint32_t nameLen = 0;
    std::memcpy(&nameLen, data + offset, sizeof(nameLen));
    offset += sizeof(nameLen);

    if (offset + nameLen > size)
    {
        LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Incomplete mesh name");
        return nullptr;
    }

    std::string meshName(nameLen, '\0');
    if (nameLen > 0)
    {
        std::memcpy(meshName.data(), data + offset, nameLen);
        offset += nameLen;
    }

    const size_t verticesBytes = header.vertexCount * sizeof(SkeletalVertex);
    const size_t indicesBytes = header.indexCount * sizeof(unsigned int);

    if (offset + verticesBytes + indicesBytes > size)
    {
        LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Incomplete vertices or indices");
        return nullptr;
    }

    std::vector<SkeletalVertex> vertices(header.vertexCount);
    std::memcpy(vertices.data(), data + offset, verticesBytes);
    offset += verticesBytes;

    std::vector<unsigned int> indices(header.indexCount);
    std::memcpy(indices.data(), data + offset, indicesBytes);
    offset += indicesBytes;

    auto asset = CreateRef<SkeletalMeshAsset>(meta.uuid);
    asset->m_LocalAABB = aabb;
    asset->m_MeshName = std::move(meshName);
    asset->m_Vertices = std::move(vertices);
    asset->m_Indices = std::move(indices);

    if (header.version >= 2 && offset + sizeof(uint32_t) <= size)
    {
        uint32_t blendShapeCount = 0;
        std::memcpy(&blendShapeCount, data + offset, sizeof(uint32_t));
        offset += sizeof(uint32_t);

        asset->m_BlendShapes.reserve(blendShapeCount);
        for (uint32_t s = 0; s < blendShapeCount; ++s)
        {
            if (offset + sizeof(uint32_t) > size)
            {
                LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Incomplete blendshape name length at index {}", s);
                return nullptr;
            }

            uint32_t shapeNameLen = 0;
            std::memcpy(&shapeNameLen, data + offset, sizeof(uint32_t));
            offset += sizeof(uint32_t);

            if (offset + shapeNameLen + sizeof(uint32_t) > size)
            {
                LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Incomplete blendshape header at index {}", s);
                return nullptr;
            }

            BlendShapeData shape;
            shape.name.resize(shapeNameLen);
            if (shapeNameLen > 0)
            {
                std::memcpy(shape.name.data(), data + offset, shapeNameLen);
                offset += shapeNameLen;
            }

            uint32_t deltaCount = 0;
            std::memcpy(&deltaCount, data + offset, sizeof(uint32_t));
            offset += sizeof(uint32_t);

            const size_t deltaBytes = static_cast<size_t>(deltaCount) * sizeof(BlendShapeDelta);
            if (offset + deltaBytes > size)
            {
                LOG_ERROR("SkeletalMeshLoader::LoadFromMemory: Incomplete blendshape deltas at index {}", s);
                return nullptr;
            }

            shape.deltas.resize(deltaCount);
            if (deltaCount > 0)
            {
                std::memcpy(shape.deltas.data(), data + offset, deltaBytes);
                offset += deltaBytes;
            }

            asset->m_BlendShapes.push_back(std::move(shape));
        }
    }

    return asset;
}

Ref<Asset> SkeletalMeshLoader::Load(const std::filesystem::path& assetPath, const AssetMeta& meta)
{
    std::ifstream file(assetPath, std::ios::binary | std::ios::ate);
    if (!file)
    {
        LOG_ERROR("Cannot open: {}", assetPath.string());
        return nullptr;
    }

    std::streamsize fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    if (fileSize < static_cast<std::streamsize>(sizeof(SkeletalMeshCacheHeader)))
    {
        LOG_ERROR("File too small: {}", assetPath.string());
        return nullptr;
    }

    std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char*>(buffer.data()), fileSize))
    {
        LOG_ERROR("Failed to read file: {}", assetPath.string());
        return nullptr;
    }

    return LoadFromMemory(buffer.data(), buffer.size(), meta);
}

}
