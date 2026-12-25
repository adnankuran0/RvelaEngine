#include "editorpch.h"
#include "Asset/AssetRegistry.h"
#include "TerrainSerializer.h"
#include "Asset/CacheTypes/TerrainFileHeader.h"
#include "Asset/AssetMeta.h"
#include "Core/Log.h"
#include "stb/stb_image.h"
#include <miniz/miniz.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <cctype>

namespace rv {

using json = nlohmann::json;

namespace {

void WriteBE32(std::vector<uint8_t>& out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

void WritePNGChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, uint32_t length)
{
    WriteBE32(out, length);
    size_t typeOffset = out.size();
    out.insert(out.end(), reinterpret_cast<const uint8_t*>(type), reinterpret_cast<const uint8_t*>(type) + 4);
    if (length > 0 && data)
    {
        out.insert(out.end(), data, data + length);
    }
    mz_ulong crc = mz_crc32(MZ_CRC32_INIT, out.data() + typeOffset, 4 + length);
    WriteBE32(out, static_cast<uint32_t>(crc));
}

float SampleRawFloatBilinear(const std::vector<float>& src, uint32_t srcW, uint32_t srcH, float u, float v)
{
    if (src.empty() || srcW == 0 || srcH == 0)
        return 0.0f;

    u = std::clamp(u, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);

    float fx = u * static_cast<float>(srcW - 1);
    float fy = v * static_cast<float>(srcH - 1);

    uint32_t x0 = std::min(static_cast<uint32_t>(fx), srcW - 1);
    uint32_t y0 = std::min(static_cast<uint32_t>(fy), srcH - 1);
    uint32_t x1 = std::min(x0 + 1, srcW - 1);
    uint32_t y1 = std::min(y0 + 1, srcH - 1);

    float tx = fx - static_cast<float>(x0);
    float ty = fy - static_cast<float>(y0);

    float h00 = src[static_cast<size_t>(y0) * srcW + x0];
    float h10 = src[static_cast<size_t>(y0) * srcW + x1];
    float h01 = src[static_cast<size_t>(y1) * srcW + x0];
    float h11 = src[static_cast<size_t>(y1) * srcW + x1];

    return glm::mix(glm::mix(h00, h10, tx), glm::mix(h01, h11, tx), ty);
}

} // namespace

Ref<TerrainAsset> TerrainSerializer::CreateNew(const std::filesystem::path& path,
                                               AssetRegistry& registry,
                                               uint32_t heightResolution,
                                               float worldWidth,
                                               float worldLength,
                                               float maxHeight)
{
    AssetMeta meta = registry.GetOrCreateMeta(path);
    meta.importerID = "TerrainLoader";

    auto asset = CreateRef<TerrainAsset>(meta.uuid);
    asset->Initialize(heightResolution, worldWidth, worldLength, maxHeight);

    if (!Save(asset, path, &registry))
        return nullptr;

    return asset;
}

bool TerrainSerializer::Save(const Ref<TerrainAsset>& asset,
                             const std::filesystem::path& path,
                             AssetRegistry* registry)
{
    if (!asset || !asset->IsValid())
    {
        LOG_ERROR("TerrainSerializer::Save: Invalid terrain asset");
        return false;
    }

    asset->RebuildDependencies();

    const uint32_t heightRes = asset->GetHeightResolution();
    const uint32_t splatRes = asset->GetSplatResolution();
    const uint32_t folliageRes = asset->GetGrassResolution();
    const uint32_t folliageCount = static_cast<uint32_t>(asset->GetGrassPrototypes().size());
    const uint32_t propCount = static_cast<uint32_t>(asset->GetTreeInstances().size());

    std::string metaJsonStr = asset->SerializeMetadataJson().dump();

    const size_t heightsBytes = static_cast<size_t>(heightRes) * heightRes * sizeof(float);
    const size_t quads = heightRes - 1;
    const size_t holeBytes = quads * quads * sizeof(uint8_t);
    const size_t splatMapBytes = static_cast<size_t>(splatRes) * splatRes * 4;
    const size_t folliageMapBytes = static_cast<size_t>(folliageRes) * folliageRes;
    const size_t totalFolliageBytes = static_cast<size_t>(folliageCount) * folliageMapBytes;
    const size_t propBytes = static_cast<size_t>(propCount) * (sizeof(TerrainTreeInstancePacked) + sizeof(TerrainPropSamplesPacked));

    const size_t uncompressedBytes = heightsBytes + holeBytes + (2 * splatMapBytes) + totalFolliageBytes + propBytes;
    std::vector<uint8_t> rawPayload(uncompressedBytes, 0u);

    size_t offset = 0;
    std::memcpy(rawPayload.data() + offset, asset->GetHeights().data(), heightsBytes);
    offset += heightsBytes;

    std::memcpy(rawPayload.data() + offset, asset->GetHoleMask().data(), holeBytes);
    offset += holeBytes;

    std::memcpy(rawPayload.data() + offset, asset->GetSplatMap(0).data(), splatMapBytes);
    offset += splatMapBytes;

    std::memcpy(rawPayload.data() + offset, asset->GetSplatMap(1).data(), splatMapBytes);
    offset += splatMapBytes;

    for (uint32_t i = 0; i < folliageCount; ++i)
    {
        if (i < asset->m_GrassDensityMaps.size() && asset->m_GrassDensityMaps[i].size() == folliageMapBytes)
        {
            std::memcpy(rawPayload.data() + offset, asset->m_GrassDensityMaps[i].data(), folliageMapBytes);
        }
        offset += folliageMapBytes;
    }

    for (uint32_t i = 0; i < propCount; ++i)
    {
        const auto& src = asset->GetTreeInstances()[i];
        TerrainTreeInstancePacked packed{};
        packed.normX = src.normalizedXZ.x;
        packed.normZ = src.normalizedXZ.y;
        if (src.prototypeIndex < asset->GetTreePrototypes().size())
        {
            const auto& proto = asset->GetTreePrototypes()[src.prototypeIndex];
            packed.rotationY = src.Yaw(proto);
            packed.scale = src.Scale(proto);
        }
        packed.prototypeIndex = src.prototypeIndex;
        packed.verticalOffset = src.verticalOffset;
        std::memcpy(rawPayload.data() + offset, &packed, sizeof(packed));
        offset += sizeof(packed);
    }

    for (const auto& prop : asset->GetTreeInstances())
    {
        const TerrainPropSamplesPacked samples{ prop.yawSample, prop.scaleSample, prop.orientationSample.x, prop.orientationSample.y };
        std::memcpy(rawPayload.data() + offset, &samples, sizeof(samples));
        offset += sizeof(samples);
    }

    mz_ulong compressedBound = mz_compressBound(static_cast<mz_ulong>(uncompressedBytes));
    std::vector<uint8_t> compressedPayload(compressedBound);
    mz_ulong compressedSize = compressedBound;
    int cmpStatus = mz_compress2(
        compressedPayload.data(),
        &compressedSize,
        rawPayload.data(),
        static_cast<mz_ulong>(uncompressedBytes),
        MZ_BEST_SPEED
    );

    TerrainFileHeader header{};
    header.magic = MAGIC_TERRAIN;
    header.version = TERRAIN_FILE_VERSION;
    header.heightResolution = heightRes;
    header.splatResolution = splatRes;
    header.grassResolution = folliageRes;
    header.grassPrototypeCount = folliageCount;
    header.treeInstanceCount = propCount;
    header.worldWidth = asset->GetWorldWidth();
    header.worldLength = asset->GetWorldLength();
    header.maxHeight = asset->GetMaxHeight();
    header.metadataJsonBytes = static_cast<uint32_t>(metaJsonStr.size());
    header.uncompressedPayloadBytes = uncompressedBytes;

    const uint8_t* writePayloadPtr = nullptr;
    size_t writePayloadSize = 0;

    if (cmpStatus == MZ_OK)
    {
        header.flags = TERRAIN_FLAG_COMPRESSED;
        header.compressedPayloadBytes = compressedSize;
        writePayloadPtr = compressedPayload.data();
        writePayloadSize = static_cast<size_t>(compressedSize);
    }
    else
    {
        header.flags = 0;
        header.compressedPayloadBytes = uncompressedBytes;
        writePayloadPtr = rawPayload.data();
        writePayloadSize = uncompressedBytes;
    }

    if (propCount)
        header.flags |= TERRAIN_FLAG_PROP_SAMPLES;

    std::error_code ec;
    if (path.has_parent_path())
        std::filesystem::create_directories(path.parent_path(), ec);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file)
    {
        LOG_ERROR("TerrainSerializer::Save: Cannot write '{}'", path.string());
        return false;
    }

    file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!metaJsonStr.empty())
        file.write(metaJsonStr.data(), static_cast<std::streamsize>(metaJsonStr.size()));
    file.write(reinterpret_cast<const char*>(writePayloadPtr), static_cast<std::streamsize>(writePayloadSize));
    file.close();

    if (!file.good())
    {
        LOG_ERROR("TerrainSerializer::Save: Stream error writing '{}'", path.string());
        return false;
    }

    if (registry)
    {
        AssetMeta meta = registry->GetOrCreateMeta(path);
        meta.uuid = asset->GetUUID();
        meta.importerID = "TerrainLoader";
        meta.dependencies = asset->GetDependencies();
        std::error_code lwtEc;
        auto lastWrite = std::filesystem::last_write_time(path, lwtEc);
        if (!lwtEc)
        {
            meta.lastWriteTime = std::chrono::duration_cast<std::chrono::seconds>(
                lastWrite.time_since_epoch()).count();
        }
        registry->SaveMeta(path, meta);
        registry->RegisterPath(meta.uuid, path);
    }
    else
    {
        auto metaPath = AssetMeta::GetMetaPath(path);
        AssetMeta meta;
        if (!meta.LoadFromFile(metaPath))
        {
            meta.uuid = asset->GetUUID();
            meta.importerID = "TerrainLoader";
        }
        meta.dependencies = asset->GetDependencies();
        std::error_code lwtEc;
        auto lastWrite = std::filesystem::last_write_time(path, lwtEc);
        if (!lwtEc)
        {
            meta.lastWriteTime = std::chrono::duration_cast<std::chrono::seconds>(
                lastWrite.time_since_epoch()).count();
        }
        meta.SaveToFile(metaPath);
    }

    asset->SetAssetDirty(false);
    return true;
}

bool TerrainSerializer::ImportHeightmap(const Ref<TerrainAsset>& asset,
                                        const std::filesystem::path& imageOrRawPath,
                                        bool flipY)
{
    if (!asset || !asset->IsValid())
        return false;

    std::string ext = imageOrRawPath.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    std::vector<float> sourceHeights;
    uint32_t srcW = 0;
    uint32_t srcH = 0;

    if (ext == ".r16" || ext == ".raw")
    {
        std::ifstream file(imageOrRawPath, std::ios::binary | std::ios::ate);
        if (!file)
        {
            LOG_ERROR("TerrainSerializer::ImportHeightmap: Cannot open RAW file '{}'", imageOrRawPath.string());
            return false;
        }

        std::streamsize bytes = file.tellg();
        if (bytes < 18 || (bytes % 2) != 0)
        {
            LOG_ERROR("TerrainSerializer::ImportHeightmap: Invalid 16-bit RAW size ({} bytes)", bytes);
            return false;
        }

        size_t sampleCount = static_cast<size_t>(bytes) / sizeof(uint16_t);
        uint32_t side = static_cast<uint32_t>(std::round(std::sqrt(static_cast<double>(sampleCount))));
        if (static_cast<size_t>(side) * side != sampleCount)
        {
            LOG_ERROR("TerrainSerializer::ImportHeightmap: RAW file must be square 16-bit samples");
            return false;
        }

        file.seekg(0, std::ios::beg);
        std::vector<uint16_t> samples(sampleCount);
        if (!file.read(reinterpret_cast<char*>(samples.data()), bytes))
            return false;

        srcW = side;
        srcH = side;
        sourceHeights.resize(sampleCount);
        for (uint32_t y = 0; y < srcH; ++y)
        {
            uint32_t srcRow = flipY ? (srcH - 1 - y) : y;
            for (uint32_t x = 0; x < srcW; ++x)
            {
                sourceHeights[static_cast<size_t>(y) * srcW + x] =
                    static_cast<float>(samples[static_cast<size_t>(srcRow) * srcW + x]) / 65535.0f;
            }
        }
    }
    else
    {
        stbi_set_flip_vertically_on_load(flipY ? 1 : 0);
        int w = 0, h = 0, channels = 0;
        std::string pathStr = imageOrRawPath.string();

        if (stbi_is_16_bit(pathStr.c_str()))
        {
            stbi_us* pixels16 = stbi_load_16(pathStr.c_str(), &w, &h, &channels, 1);
            stbi_set_flip_vertically_on_load(0);
            if (!pixels16 || w <= 0 || h <= 0)
            {
                if (pixels16) stbi_image_free(pixels16);
                LOG_ERROR("TerrainSerializer::ImportHeightmap: Failed to decode 16-bit image '{}'", pathStr);
                return false;
            }
            srcW = static_cast<uint32_t>(w);
            srcH = static_cast<uint32_t>(h);
            sourceHeights.resize(static_cast<size_t>(srcW) * srcH);
            for (size_t i = 0; i < sourceHeights.size(); ++i)
                sourceHeights[i] = static_cast<float>(pixels16[i]) / 65535.0f;
            stbi_image_free(pixels16);
        }
        else
        {
            stbi_uc* pixels8 = stbi_load(pathStr.c_str(), &w, &h, &channels, 1);
            stbi_set_flip_vertically_on_load(0);
            if (!pixels8 || w <= 0 || h <= 0)
            {
                if (pixels8) stbi_image_free(pixels8);
                LOG_ERROR("TerrainSerializer::ImportHeightmap: Failed to decode image '{}'", pathStr);
                return false;
            }
            srcW = static_cast<uint32_t>(w);
            srcH = static_cast<uint32_t>(h);
            sourceHeights.resize(static_cast<size_t>(srcW) * srcH);
            for (size_t i = 0; i < sourceHeights.size(); ++i)
                sourceHeights[i] = static_cast<float>(pixels8[i]) / 255.0f;
            stbi_image_free(pixels8);
        }
    }

    uint32_t dstRes = asset->GetHeightResolution();
    auto& dstHeights = asset->GetHeightsMutable();
    for (uint32_t z = 0; z < dstRes; ++z)
    {
        float v = static_cast<float>(z) / static_cast<float>(dstRes - 1);
        for (uint32_t x = 0; x < dstRes; ++x)
        {
            float u = static_cast<float>(x) / static_cast<float>(dstRes - 1);
            dstHeights[static_cast<size_t>(z) * dstRes + x] = SampleRawFloatBilinear(sourceHeights, srcW, srcH, u, v);
        }
    }

    asset->MarkAllHeightsDirty();
    return true;
}

bool TerrainSerializer::ExportHeightmapPNG16(const Ref<TerrainAsset>& asset,
                                             const std::filesystem::path& outputPath)
{
    if (!asset || !asset->IsValid())
        return false;

    const uint32_t res = asset->GetHeightResolution();
    const auto& heights = asset->GetHeights();

    const size_t rowBytes = 1 + static_cast<size_t>(res) * 2;
    std::vector<uint8_t> rawScanlines(rowBytes * res, 0u);

    for (uint32_t z = 0; z < res; ++z)
    {
        size_t rowOffset = static_cast<size_t>(z) * rowBytes;
        rawScanlines[rowOffset] = 0u; // Filter type None
        for (uint32_t x = 0; x < res; ++x)
        {
            float h = std::clamp(heights[static_cast<size_t>(z) * res + x], 0.0f, 1.0f);
            uint16_t q = static_cast<uint16_t>(std::round(h * 65535.0f));
            rawScanlines[rowOffset + 1 + x * 2 + 0] = static_cast<uint8_t>((q >> 8) & 0xFF);
            rawScanlines[rowOffset + 1 + x * 2 + 1] = static_cast<uint8_t>(q & 0xFF);
        }
    }

    mz_ulong compBound = mz_compressBound(static_cast<mz_ulong>(rawScanlines.size()));
    std::vector<uint8_t> idatData(compBound);
    mz_ulong idatLen = compBound;
    if (mz_compress2(idatData.data(), &idatLen, rawScanlines.data(), static_cast<mz_ulong>(rawScanlines.size()), MZ_DEFAULT_COMPRESSION) != MZ_OK)
    {
        LOG_ERROR("TerrainSerializer::ExportHeightmapPNG16: Deflate compression failed");
        return false;
    }

    std::vector<uint8_t> png;
    png.reserve(64 + idatLen);

    static constexpr uint8_t signature[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    png.insert(png.end(), signature, signature + 8);

    uint8_t ihdr[13] = {};
    ihdr[0] = static_cast<uint8_t>((res >> 24) & 0xFF);
    ihdr[1] = static_cast<uint8_t>((res >> 16) & 0xFF);
    ihdr[2] = static_cast<uint8_t>((res >> 8) & 0xFF);
    ihdr[3] = static_cast<uint8_t>(res & 0xFF);
    ihdr[4] = ihdr[0];
    ihdr[5] = ihdr[1];
    ihdr[6] = ihdr[2];
    ihdr[7] = ihdr[3];
    ihdr[8] = 16; // 16-bit
    ihdr[9] = 0;  // Grayscale
    ihdr[10] = 0; // Compression
    ihdr[11] = 0; // Filter
    ihdr[12] = 0; // Interlace
    WritePNGChunk(png, "IHDR", ihdr, sizeof(ihdr));
    WritePNGChunk(png, "IDAT", idatData.data(), static_cast<uint32_t>(idatLen));
    WritePNGChunk(png, "IEND", nullptr, 0);

    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        LOG_ERROR("TerrainSerializer::ExportHeightmapPNG16: Cannot write '{}'", outputPath.string());
        return false;
    }
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return out.good();
}

bool TerrainSerializer::ExportHeightmapRAW16(const Ref<TerrainAsset>& asset,
                                             const std::filesystem::path& outputPath)
{
    if (!asset || !asset->IsValid())
        return false;

    const auto& heights = asset->GetHeights();
    std::vector<uint16_t> samples(heights.size());
    for (size_t i = 0; i < heights.size(); ++i)
    {
        float h = std::clamp(heights[i], 0.0f, 1.0f);
        samples[i] = static_cast<uint16_t>(std::round(h * 65535.0f));
    }

    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        LOG_ERROR("TerrainSerializer::ExportHeightmapRAW16: Cannot write '{}'", outputPath.string());
        return false;
    }
    out.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(samples.size() * sizeof(uint16_t)));
    return out.good();
}

}
