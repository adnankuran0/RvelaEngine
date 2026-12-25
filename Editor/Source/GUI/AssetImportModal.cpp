#include "editorpch.h"
#include "Core/Path.h"
#include "AssetImportModal.h"
#include "Asset/AssetImportPipeline.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Core/ProjectManager.h"
#include "EditorUtils.h"
#include "GUI/EditorToast.h"
#include "GUI/Panels/AssetBrowserPanel.h"
#include "GUI/Style.h"
#include <imgui.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rv {

namespace {

struct ImportModalState
{
    bool isImporting = false;
    bool shouldOpenPopup = false;
    std::atomic<bool> cancelRequested{ false };
    std::atomic<size_t> completedCount{ 0 };
    std::atomic<size_t> totalCount{ 0 };
    std::atomic<float> currentFileProgress{ 0.0f };
    std::atomic<bool> finished{ false };
    std::mutex mutex;
    std::string title = "Importing Assets";
    std::string currentFile;
    std::string currentStage;
    std::thread worker;

    ~ImportModalState()
    {
        if (worker.joinable())
            worker.join();
    }
};

ImportModalState s_ImportState;

void FinishImportOnMainThread(size_t totalProcessed, bool wasCancelled)
{
    auto& registry = AssetManager::Get().GetRegistry();
    if (!registry.GetAssetDir().empty())
        registry.Scan(registry.GetAssetDir());

    EditorUtils::ClearAssetFileNameCache();
    AssetBrowserPanel::RequestRefresh();

    if (wasCancelled)
        EditorToast::Warning("Import cancelled (" + std::to_string(totalProcessed) + " processed)");
    else
        EditorToast::Success("Imported " + std::to_string(totalProcessed) + " asset(s)");
}

} // namespace

bool AssetImportModal::IsImporting()
{
    return s_ImportState.isImporting;
}

void AssetImportModal::Shutdown()
{
    s_ImportState.cancelRequested.store(true);
    if (s_ImportState.worker.joinable())
        s_ImportState.worker.join();
    s_ImportState.isImporting = false;
}

void AssetImportModal::StartImportFiles(
    AssetImportPipeline& pipeline,
    std::vector<std::filesystem::path> files,
    bool forceReimport)
{
    if (s_ImportState.isImporting || files.empty())
        return;

    if (s_ImportState.worker.joinable())
        s_ImportState.worker.join();

    s_ImportState.isImporting = true;
    s_ImportState.shouldOpenPopup = true;
    s_ImportState.cancelRequested.store(false);
    s_ImportState.completedCount.store(0);
    s_ImportState.totalCount.store(files.size());
    s_ImportState.currentFileProgress.store(0.0f);
    s_ImportState.finished.store(false);
    s_ImportState.title = forceReimport ? "Reimporting Assets" : "Importing Assets";
    {
        std::lock_guard<std::mutex> lock(s_ImportState.mutex);
        s_ImportState.currentFile = files.front().filename().string();
        s_ImportState.currentStage.clear();
    }

    s_ImportState.worker = std::thread([&pipeline, files = std::move(files), forceReimport]() {
        auto& registry = AssetManager::Get().GetRegistry();

        auto progressCb = [](float p, const std::string& stage) {
            s_ImportState.currentFileProgress.store(std::clamp(p, 0.0f, 1.0f));
            std::lock_guard<std::mutex> lock(s_ImportState.mutex);
            s_ImportState.currentStage = stage;
        };

        for (size_t i = 0; i < files.size(); ++i)
        {
            if (s_ImportState.cancelRequested.load())
                break;

            s_ImportState.currentFileProgress.store(0.0f);
            {
                std::lock_guard<std::mutex> lock(s_ImportState.mutex);
                s_ImportState.currentFile = files[i].filename().string();
                s_ImportState.currentStage.clear();
            }

            pipeline.ImportAsset(files[i], registry, forceReimport, progressCb);
            s_ImportState.currentFileProgress.store(0.0f);
            s_ImportState.completedCount.store(i + 1);
        }

        s_ImportState.finished.store(true);
    });
}

void AssetImportModal::StartReimportAll(AssetImportPipeline& pipeline)
{
    if (s_ImportState.isImporting || !ProjectManager::IsProjectLoaded())
        return;

    std::vector<std::filesystem::path> files;
    const std::filesystem::path assetDir = ProjectManager::GetAssetDirectory();
    std::error_code ec;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(assetDir, ec))
    {
        if (ec || !entry.is_regular_file())
            continue;
        const auto& p = entry.path();
        if (p.string().find(".cache") != std::string::npos)
            continue;
        if (p.extension() == ".rmeta")
            continue;
        files.push_back(p);
    }

    if (files.empty())
    {
        EditorToast::Info("No assets found to reimport");
        return;
    }

    StartImportFiles(pipeline, std::move(files), true);
}

void AssetImportModal::Draw()
{
    if (!s_ImportState.isImporting)
        return;

    const char* popupId = "##AssetImportProgressModal";
    if (s_ImportState.shouldOpenPopup)
    {
        ImGui::OpenPopup(popupId);
        s_ImportState.shouldOpenPopup = false;
    }

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(420.0f, 0.0f), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar))
    {
        const ThemeTokens& tokens = GetThemeTokens();

        PushFont(EditorFont::Heading);
        ImGui::TextUnformatted(s_ImportState.title.c_str());
        PopFont();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const size_t done = s_ImportState.completedCount.load();
        const size_t total = std::max<size_t>(s_ImportState.totalCount.load(), 1);
        const float curProgress = (done < total) ? std::clamp(s_ImportState.currentFileProgress.load(), 0.0f, 1.0f) : 0.0f;
        const float progress = std::clamp((static_cast<float>(done) + curProgress) / static_cast<float>(total), 0.0f, 1.0f);
        const int percent = static_cast<int>(std::round(progress * 100.0f));

        char overlay[64];
        if (total == 1)
            snprintf(overlay, sizeof(overlay), "%d%%", percent);
        else
            snprintf(overlay, sizeof(overlay), "%d%% (%zu / %zu)", percent, done, total);
        ImGui::ProgressBar(progress, ImVec2(390.0f, 22.0f), overlay);

        std::string curFile;
        std::string curStage;
        {
            std::lock_guard<std::mutex> lock(s_ImportState.mutex);
            curFile = s_ImportState.currentFile;
            curStage = s_ImportState.currentStage;
        }
        if (!curStage.empty())
            ImGui::TextColored(tokens.TextMuted, "Processing: %s (%s)", curFile.c_str(), curStage.c_str());
        else
            ImGui::TextColored(tokens.TextMuted, "Processing: %s", curFile.c_str());

        ImGui::Spacing();

        if (!s_ImportState.finished.load())
        {
            const bool cancelling = s_ImportState.cancelRequested.load();
            if (cancelling)
                ImGui::BeginDisabled();
            if (ImGui::Button(cancelling ? "Cancelling..." : "Cancel", ImVec2(110.0f, 26.0f)))
                s_ImportState.cancelRequested.store(true);
            if (cancelling)
                ImGui::EndDisabled();
        }
        else
        {
            if (s_ImportState.worker.joinable())
                s_ImportState.worker.join();

            const bool wasCancelled = s_ImportState.cancelRequested.load();
            s_ImportState.isImporting = false;
            ImGui::CloseCurrentPopup();
            FinishImportOnMainThread(done, wasCancelled);
        }

        ImGui::EndPopup();
    }
}

}
