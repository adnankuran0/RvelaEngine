#include "rvelapch.h"
#include "TerrainLoader.h"
#include "Asset/Types/TerrainAsset.h"
#include "Asset/CacheTypes/TerrainFileHeader.h"
#include "Asset/AssetMeta.h"
#include "Core/Log.h"
#include <miniz/miniz.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <cstring>

namespace rv {

using json = nlohmann::json;

Ref<Asset> TerrainLoader::LoadFromMemory(const uint8_t* data, size_t size, const AssetMeta& meta)
{
    if (!data || size < sizeof(TerrainFileHeader))
    {
        LOG_ERROR("TerrainLoader::LoadFromMemory: Buffer too small");
        return nullptr;
    }

    size_t offset = 0;
    TerrainFileHeader header{};
    std::memcpy(&header, data + offset, sizeof(header));
    offset += sizeof(header);

    if (header.magic != MAGIC_TERRAIN)
    {
        LOG_ERROR("TerrainLoader::LoadFromMemory: Invalid magic (0x{:X})", header.magic);
        return nullptr;
    }

    if (header.version != TERRAIN_FILE_VERSION)
    {
        LOG_ERROR("TerrainLoader::LoadFromMemory: Unsupported version {}", header.version);
        return nullptr;
    }

    if (header.heightResolution < 3 || header.splatResolution == 0 || header.grassResolution == 0)
    {
        LOG_ERROR("TerrainLoader::LoadFromMemory: Invalid terrain resolutions");
        return nullptr;
    }

    if (offset + header.metadataJsonBytes + header.compressedPayloadBytes > size)
    {
        LOG_ERROR("TerrainLoader::LoadFromMemory: Truncated terrain file");
        return nullptr;
    }

    std::string metaJsonStr;
    if (header.metadataJsonBytes > 0)
    {
        metaJsonStr.assign(reinterpret_cast<const char*>(data + offset), header.metadataJsonBytes);
        offset += header.metadataJsonBytes;
    }

    std::vector<uint8_t> payload;
    const uint8_t* payloadPtr = nullptr;
    size_t payloadSize = 0;

    if ((header.flags & TERRAIN_FLAG_COMPRESSED) != 0)
    {
        payload.resize(static_cast<size_t>(header.uncompressedPayloadBytes));
        mz_ulong destLen = static_cast<mz_ulong>(header.uncompressedPayloadBytes);
        int status = mz_uncompress(
            payload.data(),
            &destLen,
            data + offset,
            static_cast<mz_ulong>(header.compressedPayloadBytes)
        );
        if (status != MZ_OK || destLen != header.uncompressedPayloadBytes)
        {
            LOG_ERROR("TerrainLoader::LoadFromMemory: Failed to decompress terrain payload (status {})", status);
            return nullptr;
        }
        payloadPtr = payload.data();
        payloadSize = payload.size();
    }
    else
    {
        payloadPtr = data + offset;
        payloadSize = static_cast<size_t>(header.uncompressedPayloadBytes);
        if (offset + payloadSize > size)
        {
            LOG_ERROR("TerrainLoader::LoadFromMemory: Raw payload exceeds buffer size");
            return nullptr;
        }
    }

    const size_t heightsBytes = static_cast<size_t>(header.heightResolution) * header.heightResolution * sizeof(float);
    const size_t quads = header.heightResolution - 1;
    const size_t holeBytes = quads * quads * sizeof(uint8_t);
    const size_t splatMapBytes = static_cast<size_t>(header.splatResolution) * header.splatResolution * 4;
    const size_t singleGrassBytes = static_cast<size_t>(header.grassResolution) * header.grassResolution;
    const size_t totalGrassBytes = static_cast<size_t>(header.grassPrototypeCount) * singleGrassBytes;
    const size_t treeBytes = static_cast<size_t>(header.treeInstanceCount) * sizeof(TerrainTreeInstancePacked);

    const bool hasSamples = (header.flags & TERRAIN_FLAG_PROP_SAMPLES) != 0;
    const size_t sampleBytes = hasSamples ? static_cast<size_t>(header.treeInstanceCount) * sizeof(TerrainPropSamplesPacked) : 0;
    const size_t expectedPayload = heightsBytes + holeBytes + (2 * splatMapBytes) + totalGrassBytes + treeBytes + sampleBytes;
    if (payloadSize < expectedPayload)
    {
        LOG_ERROR("TerrainLoader::LoadFromMemory: Payload size mismatch (got {}, expected {})", payloadSize, expectedPayload);
        return nullptr;
    }

    auto asset = CreateRef<TerrainAsset>(meta.uuid);
    asset->m_HeightResolution = header.heightResolution;
    asset->m_SplatResolution = header.splatResolution;
    asset->m_GrassResolution = header.grassResolution;
    asset->m_WorldWidth = std::max(1.0f, header.worldWidth);
    asset->m_WorldLength = std::max(1.0f, header.worldLength);
    asset->m_MaxHeight = std::max(0.1f, header.maxHeight);

    if (!metaJsonStr.empty())
    {
        json j = json::parse(metaJsonStr, nullptr, false);
        if (!j.is_discarded())
            asset->DeserializeMetadataJson(j);
    }

    size_t pOff = 0;

    asset->m_Heights.resize(static_cast<size_t>(header.heightResolution) * header.heightResolution);
    std::memcpy(asset->m_Heights.data(), payloadPtr + pOff, heightsBytes);
    pOff += heightsBytes;

    asset->m_HoleMask.resize(holeBytes);
    std::memcpy(asset->m_HoleMask.data(), payloadPtr + pOff, holeBytes);
    pOff += holeBytes;

    asset->m_SplatMaps[0].resize(splatMapBytes);
    std::memcpy(asset->m_SplatMaps[0].data(), payloadPtr + pOff, splatMapBytes);
    pOff += splatMapBytes;

    asset->m_SplatMaps[1].resize(splatMapBytes);
    std::memcpy(asset->m_SplatMaps[1].data(), payloadPtr + pOff, splatMapBytes);
    pOff += splatMapBytes;

    asset->m_GrassDensityMaps.resize(header.grassPrototypeCount);
    for (uint32_t g = 0; g < header.grassPrototypeCount; ++g)
    {
        asset->m_GrassDensityMaps[g].resize(singleGrassBytes);
        std::memcpy(asset->m_GrassDensityMaps[g].data(), payloadPtr + pOff, singleGrassBytes);
        pOff += singleGrassBytes;
    }
    while (asset->m_GrassDensityMaps.size() < asset->m_GrassPrototypes.size())
    {
        asset->m_GrassDensityMaps.emplace_back(singleGrassBytes, 0u);
    }

    asset->m_TreeInstances.resize(header.treeInstanceCount);
    for (uint32_t t = 0; t < header.treeInstanceCount; ++t)
    {
        TerrainTreeInstancePacked packed{};
        std::memcpy(&packed, payloadPtr + pOff, sizeof(packed));
        pOff += sizeof(packed);

        TerrainTreeInstance inst;
        inst.normalizedXZ = { packed.normX, packed.normZ };
        if (hasSamples)
        {
            TerrainPropSamplesPacked samples{};
            const size_t sampleOffset = expectedPayload - sampleBytes + t * sizeof(samples);
            std::memcpy(&samples, payloadPtr + sampleOffset, sizeof(samples));
            auto unit = [](float x) { return std::isfinite(x) ? std::clamp(x, 0.0f, 1.0f) : 0.5f; };
            inst.yawSample = unit(samples.yaw);
            inst.scaleSample = unit(samples.scale);
            inst.orientationSample = { unit(samples.orientationX), unit(samples.orientationY) };
        }
        else if (packed.prototypeIndex < asset->m_TreePrototypes.size())
        {
            const auto& proto = asset->m_TreePrototypes[packed.prototypeIndex];
            uint32_t h = static_cast<uint32_t>(std::lround(packed.normX * 65535.0f)) * 73856093u
                       ^ static_cast<uint32_t>(std::lround(packed.normZ * 65535.0f)) * 19349663u
                       ^ (packed.prototypeIndex * 83492791u + 17u);
            h = (h ^ (h >> 13u)) * 1274126177u;
            inst.orientationSample = { float(h & 4095u) / 4095.0f, float((h >> 12u) & 4095u) / 4095.0f };
            const float span = (proto.maxScale - proto.minScale) * proto.scaleRandomness;
            const float yawSpan = 6.28318530718f * proto.rotationRandomness;
            uint32_t seed = (t + 1u) * 2654435761u;
            seed ^= seed >> 16;
            seed *= 2246822519u;
            inst.scaleSample = std::abs(span) > 1e-6f
                ? std::clamp(0.5f + (packed.scale - (proto.minScale + proto.maxScale) * 0.5f) / span, 0.0f, 1.0f)
                : float(seed & 65535u) / 65535.0f;
            inst.yawSample = yawSpan > 1e-6f
                ? std::clamp(packed.rotationY / yawSpan, 0.0f, 1.0f)
                : float(seed >> 16) / 65535.0f;
        }
        inst.prototypeIndex = packed.prototypeIndex;
        inst.verticalOffset = packed.verticalOffset;
        asset->m_TreeInstances[t] = inst;
    }

    asset->MarkTreesDirty();
    asset->RebuildDependencies();
    asset->MarkAllHeightsDirty();
    asset->MarkAllHolesDirty();
    asset->MarkAllSplatsDirty();
    asset->SetAssetDirty(false);
    asset->SetState(AssetState::LOADED);
    return asset;
}

Ref<Asset> TerrainLoader::Load(const std::filesystem::path& assetPath, const AssetMeta& meta)
{
    std::ifstream file(assetPath, std::ios::binary | std::ios::ate);
    if (!file)
    {
        LOG_ERROR("TerrainLoader::Load: Cannot open '{}'", assetPath.string());
        return nullptr;
    }

    std::streamsize fileSize = file.tellg();
    if (fileSize < static_cast<std::streamsize>(sizeof(TerrainFileHeader)))
    {
        LOG_ERROR("TerrainLoader::Load: File too small '{}'", assetPath.string());
        return nullptr;
    }

    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char*>(buffer.data()), fileSize))
    {
        LOG_ERROR("TerrainLoader::Load: Read failed '{}'", assetPath.string());
        return nullptr;
    }

    return LoadFromMemory(buffer.data(), buffer.size(), meta);
}

}
