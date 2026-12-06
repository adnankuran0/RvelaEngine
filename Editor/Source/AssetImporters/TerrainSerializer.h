#pragma once
#include "Asset/Types/TerrainAsset.h"
#include "Asset/AssetRegistry.h"
#include "Core/Ref.h"
#include <filesystem>

namespace rv {

class TerrainSerializer
{
public:
    static Ref<TerrainAsset> CreateNew(const std::filesystem::path& path,
                                       AssetRegistry& registry,
                                       uint32_t heightResolution = 513,
                                       float worldWidth = 256.0f,
                                       float worldLength = 256.0f,
                                       float maxHeight = 64.0f);

    static bool Save(const Ref<TerrainAsset>& asset,
                     const std::filesystem::path& path,
                     AssetRegistry* registry = nullptr);

    static bool ImportHeightmap(const Ref<TerrainAsset>& asset,
                                const std::filesystem::path& imageOrRawPath,
                                bool flipY = false);

    static bool ExportHeightmapPNG16(const Ref<TerrainAsset>& asset,
                                     const std::filesystem::path& outputPath);

    static bool ExportHeightmapRAW16(const Ref<TerrainAsset>& asset,
                                     const std::filesystem::path& outputPath);
};

}
