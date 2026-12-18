#include "rvelapch.h"
#include "Asset/Loaders/AnimationTreeLoader.h"
#include "Asset/Types/AnimationTreeAsset.h"
#include "Asset/AssetMeta.h"
#include "Core/Log.h"
#include <fstream>
#include <sstream>

namespace rv {

Ref<Asset> AnimationTreeLoader::Load(const std::filesystem::path& assetPath, const AssetMeta& meta)
{
    std::ifstream file(assetPath);
    if (!file.is_open())
    {
        LOG_ERROR("Cannot open animation tree: {}", assetPath.string());
        return nullptr;
    }

    std::stringstream ss;
    ss << file.rdbuf();
    std::string content = ss.str();
    return LoadFromMemory(reinterpret_cast<const uint8_t*>(content.data()), content.size(), meta);
}

Ref<Asset> AnimationTreeLoader::LoadFromMemory(const uint8_t* data, size_t size, const AssetMeta& meta)
{
    if (!data || size == 0)
    {
        LOG_ERROR("Empty animation tree data");
        return nullptr;
    }

    try
    {
        nlohmann::json j = nlohmann::json::parse(data, data + size);
        auto asset = CreateRef<AnimationTreeAsset>(meta.uuid);
        asset->LoadFromJson(j);
        return asset;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to parse animation tree JSON: {}", e.what());
        return nullptr;
    }
}

} // namespace rv
