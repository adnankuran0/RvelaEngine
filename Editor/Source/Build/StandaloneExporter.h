#pragma once

#include <filesystem>
#include <string>

namespace rv {

class StandaloneExporter
{
public:
    static void StartExport(
        const std::filesystem::path& outputFolder,
        const std::filesystem::path& projectPath,
        const std::string& projectName,
        const std::string& iconPath);

    static void DrawModal();
    static bool IsExporting();
    static void Shutdown();
};

}
