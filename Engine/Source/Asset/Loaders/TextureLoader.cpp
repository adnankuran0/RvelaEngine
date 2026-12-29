#include "rvelapch.h"
#include "TextureLoader.h"
#include "Asset/CacheTypes/TextureCacheHeader.h"
#include "Core/Log.h"
#include "Asset/AssetMeta.h"
#include <fstream>
#include <cstring>

namespace rv {

Ref<Asset> TextureLoader::LoadFromMemory(const uint8_t* data, size_t size, const AssetMeta& meta)
{
    if (!data || size < sizeof(TextureCacheHeader))
    {
        LOG_ERROR("TextureLoader::LoadFromMemory: Buffer too small");
        return nullptr;
    }

    TextureCacheHeader header{};
    std::memcpy(&header, data, sizeof(header));

    if (header.magic != MAGIC_TEXTURE)
    {
        LOG_ERROR("TextureLoader::LoadFromMemory: Invalid magic (got 0x{:X})", header.magic);
        return nullptr;
    }

    if (header.version != TEXTURE_CACHE_VERSION)
    {
        LOG_ERROR("TextureLoader::LoadFromMemory: Version mismatch (got {}, expected {})",
            header.version, TEXTURE_CACHE_VERSION);
        return nullptr;
    }

    if (header.width == 0 || header.height == 0)
    {
        LOG_ERROR("TextureLoader::LoadFromMemory: Invalid dimensions");
        return nullptr;
    }

    if (header.dataSize == 0 || sizeof(header) + header.dataSize > size)
    {
        LOG_ERROR("TextureLoader::LoadFromMemory: Invalid or incomplete data in buffer");
        return nullptr;
    }

    std::vector<uint8_t> pixels;
    try
    {
        pixels.resize(header.dataSize);
    }
    catch (const std::bad_alloc&)
    {
        LOG_ERROR("TextureLoader::LoadFromMemory: Out of memory allocating {} bytes for texture {}",
            header.dataSize, meta.uuid.ToString());
        return nullptr;
    }
    std::memcpy(pixels.data(), data + sizeof(header), header.dataSize);

    auto asset = CreateRef<TextureAsset>(meta.uuid);
    asset->m_Width = header.width;
    asset->m_Height = header.height;
    asset->m_MipCount = header.mipCount;
    asset->m_Format = header.format;
    asset->m_SRGB = header.isSRGB != 0;
    asset->m_Pixels = std::move(pixels);

    return asset;
}

Ref<Asset> TextureLoader::Load(const std::filesystem::path& assetPath, const AssetMeta& meta)
{
    std::ifstream file(assetPath, std::ios::binary | std::ios::ate);
    if (!file)
    {
        LOG_ERROR("Cannot open: {}", assetPath.string());
        return nullptr;
    }

    std::streamsize fileSize = file.tellg();
    if (fileSize < static_cast<std::streamsize>(sizeof(TextureCacheHeader)))
    {
        LOG_ERROR("File too small: {}", assetPath.string());
        return nullptr;
    }

    file.seekg(0, std::ios::beg);

    TextureCacheHeader header{};
    if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)))
    {
        LOG_ERROR("Failed to read header: {}", assetPath.string());
        return nullptr;
    }

    if (header.magic != MAGIC_TEXTURE)
    {
        LOG_ERROR("TextureLoader::Load: Invalid magic (got 0x{:X}) in {}", header.magic, assetPath.string());
        return nullptr;
    }

    if (header.version != TEXTURE_CACHE_VERSION)
    {
        LOG_ERROR("TextureLoader::Load: Version mismatch (got {}, expected {}) in {}",
            header.version, TEXTURE_CACHE_VERSION, assetPath.string());
        return nullptr;
    }

    if (header.width == 0 || header.height == 0)
    {
        LOG_ERROR("TextureLoader::Load: Invalid dimensions in {}", assetPath.string());
        return nullptr;
    }

    const size_t totalSize = static_cast<size_t>(fileSize);
    if (header.dataSize == 0 || sizeof(header) + header.dataSize > totalSize)
    {
        LOG_ERROR("TextureLoader::Load: Invalid or incomplete data in {}", assetPath.string());
        return nullptr;
    }

    std::vector<uint8_t> pixels;
    try
    {
        pixels.resize(header.dataSize);
    }
    catch (const std::bad_alloc&)
    {
        LOG_ERROR("TextureLoader::Load: Out of memory allocating {} bytes for {}",
            header.dataSize, assetPath.string());
        return nullptr;
    }

    if (!file.read(reinterpret_cast<char*>(pixels.data()), static_cast<std::streamsize>(header.dataSize)))
    {
        LOG_ERROR("Failed to read pixel data: {}", assetPath.string());
        return nullptr;
    }

    auto asset = CreateRef<TextureAsset>(meta.uuid);
    asset->m_Width = header.width;
    asset->m_Height = header.height;
    asset->m_MipCount = header.mipCount;
    asset->m_Format = header.format;
    asset->m_SRGB = header.isSRGB != 0;
    asset->m_Pixels = std::move(pixels);

    return asset;
}

}
