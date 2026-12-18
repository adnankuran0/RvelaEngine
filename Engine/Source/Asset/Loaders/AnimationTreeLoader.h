#pragma once
#include "Asset/IAssetLoader.h"

namespace rv {

class AnimationTreeLoader : public IAssetLoader
{
public:
    std::string GetLoaderID() const override { return "AnimationTreeLoader"; }
    std::vector<std::string> GetSupportedExtensions() const override { return { ".rat" }; }
    Ref<Asset> Load(const std::filesystem::path& assetPath, const AssetMeta& meta) override;
    Ref<Asset> LoadFromMemory(const uint8_t* data, size_t size, const AssetMeta& meta) override;
};

} // namespace rv
