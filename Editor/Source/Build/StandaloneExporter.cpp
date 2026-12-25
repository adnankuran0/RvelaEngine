#include "editorpch.h"
#include "Core/Path.h"
#include "StandaloneExporter.h"
#include "Core/PakWriter.h"
#include "EditorUtils.h"
#include "GUI/EditorToast.h"
#include "GUI/Style.h"
#include <imgui.h>
#include <atomic>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace rv {

namespace {

struct ExportState
{
    bool isExporting = false;
    bool shouldOpenPopup = false;
    std::atomic<float> progress{ 0.0f };
    std::mutex mutex;
    std::string currentFile;
    bool finished = false;
    bool success = false;
    std::string errorMessage;
    std::thread worker;

    ~ExportState()
    {
        if (worker.joinable())
            worker.join();
    }
};

ExportState s_ExportState;

#if defined(_WIN32)
#pragma pack(push, 2)
struct IcoHeader
{
    uint16_t reserved;
    uint16_t type;
    uint16_t count;
};

struct IcoEntry
{
    uint8_t width;
    uint8_t height;
    uint8_t colorCount;
    uint8_t reserved;
    uint16_t planes;
    uint8_t bitCountLo;
    uint8_t bitCountHi;
    uint32_t bytesInRes;
    uint32_t imageOffset;
};

struct GrpIconEntry
{
    uint8_t width;
    uint8_t height;
    uint8_t colorCount;
    uint8_t reserved;
    uint16_t planes;
    uint16_t bitCount;
    uint32_t bytesInRes;
    uint16_t id;
};

struct GrpIconHeader
{
    uint16_t reserved;
    uint16_t type;
    uint16_t count;
};
#pragma pack(pop)

bool UpdateExecutableIcon(const std::filesystem::path& exePath, const std::filesystem::path& iconPath)
{
    if (!std::filesystem::exists(exePath) || !std::filesystem::exists(iconPath))
        return false;

    std::ifstream file(iconPath, std::ios::binary | std::ios::ate);
    if (!file.is_open())
        return false;

    std::streamsize fileSize = file.tellg();
    file.seekg(0, std::ios::beg);
    if (fileSize <= 6)
        return false;

    std::vector<uint8_t> data(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char*>(data.data()), fileSize))
        return false;

    HANDLE hUpdate = BeginUpdateResourceW(exePath.wstring().c_str(), FALSE);
    if (!hUpdate)
        return false;

    const bool isIco = (data.size() > 4 && data[0] == 0 && data[1] == 0 && data[2] == 1 && data[3] == 0);
    if (isIco)
    {
        const IcoHeader* hdr = reinterpret_cast<const IcoHeader*>(data.data());
        uint16_t count = hdr->count;
        if (data.size() < sizeof(IcoHeader) + count * sizeof(IcoEntry))
        {
            EndUpdateResourceW(hUpdate, TRUE);
            return false;
        }

        const IcoEntry* entries = reinterpret_cast<const IcoEntry*>(data.data() + sizeof(IcoHeader));
        std::vector<uint8_t> grpData(sizeof(GrpIconHeader) + count * sizeof(GrpIconEntry));
        GrpIconHeader* grpHdr = reinterpret_cast<GrpIconHeader*>(grpData.data());
        grpHdr->reserved = 0;
        grpHdr->type = 1;
        grpHdr->count = count;

        GrpIconEntry* grpEntries = reinterpret_cast<GrpIconEntry*>(grpData.data() + sizeof(GrpIconHeader));

        for (uint16_t i = 0; i < count; ++i)
        {
            if (entries[i].imageOffset + entries[i].bytesInRes > data.size())
                continue;

            UpdateResourceW(hUpdate, RT_ICON, MAKEINTRESOURCEW(i + 1), MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL),
                data.data() + entries[i].imageOffset, entries[i].bytesInRes);

            grpEntries[i].width = entries[i].width;
            grpEntries[i].height = entries[i].height;
            grpEntries[i].colorCount = entries[i].colorCount;
            grpEntries[i].reserved = entries[i].reserved;
            grpEntries[i].planes = entries[i].planes;
            grpEntries[i].bitCount = static_cast<uint16_t>(entries[i].bitCountLo | (entries[i].bitCountHi << 8));
            grpEntries[i].bytesInRes = entries[i].bytesInRes;
            grpEntries[i].id = i + 1;
        }

        UpdateResourceW(hUpdate, RT_GROUP_ICON, MAKEINTRESOURCEW(1), MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL),
            grpData.data(), static_cast<DWORD>(grpData.size()));
        EndUpdateResourceW(hUpdate, FALSE);
        return true;
    }

    std::vector<uint8_t> grpData(sizeof(GrpIconHeader) + sizeof(GrpIconEntry));
    GrpIconHeader* grpHdr = reinterpret_cast<GrpIconHeader*>(grpData.data());
    grpHdr->reserved = 0;
    grpHdr->type = 1;
    grpHdr->count = 1;

    GrpIconEntry* grpEntries = reinterpret_cast<GrpIconEntry*>(grpData.data() + sizeof(GrpIconHeader));
    grpEntries[0].width = 0;
    grpEntries[0].height = 0;
    grpEntries[0].colorCount = 0;
    grpEntries[0].reserved = 0;
    grpEntries[0].planes = 1;
    grpEntries[0].bitCount = 32;
    grpEntries[0].bytesInRes = static_cast<uint32_t>(data.size());
    grpEntries[0].id = 1;

    UpdateResourceW(hUpdate, RT_ICON, MAKEINTRESOURCEW(1), MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL),
        data.data(), static_cast<DWORD>(data.size()));
    UpdateResourceW(hUpdate, RT_GROUP_ICON, MAKEINTRESOURCEW(1), MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL),
        grpData.data(), static_cast<DWORD>(grpData.size()));
    EndUpdateResourceW(hUpdate, FALSE);
    return true;
}
#endif

} // namespace

bool StandaloneExporter::IsExporting()
{
    return s_ExportState.isExporting;
}

void StandaloneExporter::Shutdown()
{
    if (s_ExportState.worker.joinable())
        s_ExportState.worker.join();
}

void StandaloneExporter::StartExport(
    const std::filesystem::path& outputFolder,
    const std::filesystem::path& projectPath,
    const std::string& projectName,
    const std::string& iconPath)
{
    if (s_ExportState.isExporting)
        return;

    if (s_ExportState.worker.joinable())
        s_ExportState.worker.join();

    s_ExportState.isExporting = true;
    s_ExportState.shouldOpenPopup = true;
    s_ExportState.progress.store(0.0f);
    s_ExportState.finished = false;
    s_ExportState.success = false;
    s_ExportState.errorMessage.clear();
    {
        std::lock_guard<std::mutex> lock(s_ExportState.mutex);
        s_ExportState.currentFile = "Preparing export...";
    }

    s_ExportState.worker = std::thread([outputFolder, projectPath, projectName, iconPath]() {
        std::filesystem::path pakDest = outputFolder / (projectName + ".pak");

        PakBuildOptions options;
        options.projectPath = projectPath;
        options.outputPakPath = pakDest;
        options.includeEngineResources = true;
        options.progressCallback = [](const std::string& currentFile, float progress) {
            s_ExportState.progress.store(progress);
            std::lock_guard<std::mutex> lock(s_ExportState.mutex);
            s_ExportState.currentFile = currentFile;
        };

        PakBuildResult pakResult = PakWriter::BuildPak(options);

        if (pakResult.success)
        {
            {
                std::lock_guard<std::mutex> lock(s_ExportState.mutex);
                s_ExportState.currentFile = "Copying runtime executable...";
            }
            std::filesystem::path runtimeSrc = EditorUtils::FindRuntimeExecutable();
            std::filesystem::path runtimeDst = outputFolder / (projectName + ".exe");

            if (runtimeSrc.empty())
            {
                s_ExportState.success = false;
                s_ExportState.errorMessage = "RvelaRuntime.exe not found! Please build the RvelaRuntime project before exporting.";
            }
            else
            {
                std::error_code copyEc;
                std::filesystem::copy_file(runtimeSrc, runtimeDst, std::filesystem::copy_options::overwrite_existing, copyEc);
                if (copyEc)
                {
                    s_ExportState.success = false;
                    s_ExportState.errorMessage = "Failed to copy runtime executable: " + copyEc.message();
                }
                else
                {
#if defined(_WIN32)
                    std::filesystem::path iconToApply;
                    if (!iconPath.empty())
                    {
                        if (std::filesystem::exists(projectPath / iconPath))
                            iconToApply = projectPath / iconPath;
                        else if (std::filesystem::exists(iconPath))
                            iconToApply = iconPath;
                    }
                    if (iconToApply.empty())
                    {
                        const std::vector<std::string> candidates = { "icon.ico", "icon.png", "Assets/icon.ico", "Assets/icon.png" };
                        for (const auto& c : candidates)
                        {
                            if (std::filesystem::exists(projectPath / c))
                            {
                                iconToApply = projectPath / c;
                                break;
                            }
                        }
                    }
                    if (!iconToApply.empty() && std::filesystem::exists(runtimeDst))
                    {
                        UpdateExecutableIcon(runtimeDst, iconToApply);
                    }
#endif
                    s_ExportState.progress.store(1.0f);
                    s_ExportState.success = true;
                }
            }
        }
        else
        {
            s_ExportState.success = false;
            s_ExportState.errorMessage = pakResult.errorMessage;
        }

        s_ExportState.finished = true;
        if (s_ExportState.success)
            EditorToast::Success("Export completed: " + projectName + ".exe");
        else
            EditorToast::Error("Export failed: " + s_ExportState.errorMessage);
    });
}

void StandaloneExporter::DrawModal()
{
    if (s_ExportState.isExporting && s_ExportState.shouldOpenPopup)
    {
        ImGui::OpenPopup("Exporting Game##Modal");
        s_ExportState.shouldOpenPopup = false;
    }

    if (ImGui::BeginPopupModal("Exporting Game##Modal", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        const ThemeTokens& tokens = GetThemeTokens();

        if (!s_ExportState.finished)
        {
            ImGui::Text("Exporting game package, please wait...");
            ImGui::Spacing();

            float prog = s_ExportState.progress.load();
            ImGui::ProgressBar(prog, ImVec2(400.0f, 24.0f));

            std::string curFile;
            {
                std::lock_guard<std::mutex> lock(s_ExportState.mutex);
                curFile = s_ExportState.currentFile;
            }
            ImGui::TextDisabled("%s", curFile.c_str());
        }
        else
        {
            if (s_ExportState.worker.joinable())
                s_ExportState.worker.join();

            if (s_ExportState.success)
            {
                ImGui::TextColored(tokens.Success, "Game exported successfully!");
                ImGui::Spacing();
                if (ImGui::Button("OK", ImVec2(120.0f, 28.0f)))
                {
                    s_ExportState.isExporting = false;
                    ImGui::CloseCurrentPopup();
                }
            }
            else
            {
                ImGui::TextColored(tokens.Error, "Export failed: %s", s_ExportState.errorMessage.c_str());
                ImGui::Spacing();
                if (ImGui::Button("Close", ImVec2(120.0f, 28.0f)))
                {
                    s_ExportState.isExporting = false;
                    ImGui::CloseCurrentPopup();
                }
            }
        }

        ImGui::EndPopup();
    }
}

}
