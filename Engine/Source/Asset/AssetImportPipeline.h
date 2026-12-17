#pragma once
#include <filesystem>
#include <memory>
#include <vector>
#include "IAssetImporter.h"

namespace rv {

class AssetRegistry;
struct AssetMeta;

class AssetImportPipeline
{
public:
    void RegisterImporter(std::unique_ptr<IAssetImporter> importer);

    bool ImportAsset(
        const std::filesystem::path& sourcePath,
        AssetRegistry& registry,
        bool force = false,
        IAssetImporter::ImportProgressCallback progressCallback = nullptr);
    void ReimportAll(AssetRegistry& db);
    void Reimport(const std::filesystem::path& sourcePath, AssetRegistry& registry);
    bool NeedsReimport(const std::filesystem::path& sourcePath, const AssetMeta& meta) const;
    std::vector<std::filesystem::path> FindModifiedAssets(AssetRegistry& registry, bool forceCheck = false);
    bool CheckAndReimportModifiedAssets(AssetRegistry& registry, bool forceCheck = false);

private:
    IAssetImporter* FindImporter(const std::string& ext) const;
    std::vector<std::unique_ptr<IAssetImporter>> m_Importers;
};

}