#pragma once

#include <filesystem>
#include <vector>

namespace rv {

class AssetImportPipeline;

class AssetImportModal
{
public:
    static void StartImportFiles(
        AssetImportPipeline& pipeline,
        std::vector<std::filesystem::path> files,
        bool forceReimport = false);

    static void StartReimportAll(AssetImportPipeline& pipeline);

    static void Draw();
    static bool IsImporting();
    static void Shutdown();
};

}
