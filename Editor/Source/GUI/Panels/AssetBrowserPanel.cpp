#include "editorpch.h"
#include "Core/Path.h"
#include "AssetBrowserPanel.h"
#include "AssetBrowserState.h"
#include "Asset/AssetManager.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Core/ProjectManager.h"
#include "GUI/AssetImportModal.h"
#include "GUI/EditorUI.h"
#include "GUI/Style.h"
#include "ImportSettingsPanel.h"
#include "Render/IconLibrary.h"
#include "ThumbnailCache.h"
#include <algorithm>
#include <filesystem>

namespace rv {

AssetBrowserPanel* AssetBrowserPanel::s_Instance = nullptr;

namespace AssetBrowserInternal {

bool IsModelFile(const std::filesystem::path& path)
{
    std::string ext = path.extension().string();
    return ext == ".fbx" || ext == ".obj" || ext == ".gltf" || ext == ".glb";
}

bool ArePathsEqual(const std::filesystem::path& p1, const std::filesystem::path& p2)
{
    if (p1 == p2) return true;
    if (p1.empty() || p2.empty()) return false;
    std::error_code ec;
    bool eq = std::filesystem::equivalent(p1, p2, ec);
    if (!ec) return eq;
    return p1.lexically_normal() == p2.lexically_normal();
}

bool IsSubpathOf(const std::filesystem::path& child, const std::filesystem::path& parent)
{
    if (child.empty() || parent.empty()) return false;
    auto rel = child.lexically_relative(parent);
    if (rel.empty()) return false;
    return *rel.begin() != "..";
}

bool IsSelected(const AssetBrowserState& state, const std::filesystem::path& path)
{
    return std::find(state.selectedPaths.begin(), state.selectedPaths.end(), path) != state.selectedPaths.end();
}

void ClearSelection(AssetBrowserState& state)
{
    state.selectedItemPath.clear();
    state.selectedIsDir = false;
    state.selectedFileSize = 0;
    state.selectedPaths.clear();
    state.lastSelectedIndex = -1;
}

void SetSingleSelection(AssetBrowserState& state, const std::filesystem::path& path)
{
    state.selectedPaths.clear();
    state.selectedPaths.push_back(path);
    state.selectedItemPath = path;
    std::error_code ec;
    state.selectedIsDir = std::filesystem::is_directory(path, ec);
    state.selectedFileSize = state.selectedIsDir ? 0 : std::filesystem::file_size(path, ec);
    state.lastSelectedIndex = -1;
    for (size_t i = 0; i < state.cachedItems.size(); ++i)
    {
        if (state.cachedItems[i].path == path)
        {
            state.lastSelectedIndex = static_cast<int>(i);
            break;
        }
    }
}

void ResetState(AssetBrowserState& state, const std::filesystem::path& rootDirectory)
{
    state.lastRootDirectory = rootDirectory;
    state.currentDirectory = rootDirectory;
    state.navHistory.clear();
    if (!rootDirectory.empty())
    {
        state.navHistory.push_back(rootDirectory);
        state.navHistoryIndex = 0;
    }
    else
    {
        state.navHistoryIndex = -1;
    }

    ClearSelection(state);
    state.isBoxSelecting = false;
    state.deselectOthersOnMouseRelease = false;
    state.deselectTargetIndex = -1;
    state.renamingActive = false;
    state.renamingPath.clear();
    state.renameBuffer[0] = '\0';
    state.renameExtension.clear();
    state.clipboardPaths.clear();
    state.clipboardIsCut = false;
    state.searchBuffer[0] = '\0';
    state.lastSearchQuery.clear();
    state.cachedItems.clear();
    state.searchItemResults.clear();
    state.directoryTree.clear();
    state.cachedBreadcrumbs.clear();
    state.needsRefresh = true;
    state.searchResultsDirty = true;
    state.directoryTreeDirty = true;
    state.breadcrumbsDirty = true;
    state.reimportState.open = false;
    state.reimportState.path.clear();
    state.nextExistsCheck = 0.0;
}

std::string FormatFileSize(uintmax_t bytes)
{
    if (bytes < 1024) return std::to_string(bytes) + " B";
    if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " KB";
    double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f MB", mb);
    return buf;
}

bool IsEditorSupportEntry(const std::filesystem::path& path, bool isDirectory)
{
    if (!isDirectory)
        return false;

    std::string name = path.filename().string();
    if (name == ".cache" || name == ".vscode")
        return true;

    if (name == "api" && path.parent_path().filename() == "Scripts")
        return true;

    return false;
}

} // namespace AssetBrowserInternal

AssetBrowserPanel::AssetBrowserPanel()
    : EditorPanel("Asset Browser", true)
    , m_State(std::make_unique<AssetBrowserState>())
{
    s_Instance = this;
    UI::SetAssetFocusCallback([](const std::filesystem::path& p) {
        AssetBrowserPanel::FocusAsset(p);
    });
}

AssetBrowserPanel::~AssetBrowserPanel()
{
    if (s_Instance == this)
    {
        s_Instance = nullptr;
        UI::SetAssetFocusCallback(nullptr);
    }
}

const std::vector<std::filesystem::path>& AssetBrowserPanel::GetSelectedPaths()
{
    static const std::vector<std::filesystem::path> empty;
    return s_Instance ? s_Instance->m_State->selectedPaths : empty;
}

std::filesystem::path AssetBrowserPanel::GetSelectedPrimaryPath()
{
    if (!s_Instance)
        return {};
    auto& s = *s_Instance->m_State;
    if (!s.selectedItemPath.empty())
        return s.selectedItemPath;
    if (!s.selectedPaths.empty())
        return s.selectedPaths.front();
    return {};
}

void AssetBrowserPanel::ClearSelection()
{
    if (s_Instance)
        AssetBrowserInternal::ClearSelection(*s_Instance->m_State);
}

void AssetBrowserPanel::OpenImportSettings(const std::filesystem::path& path)
{
    if (!s_Instance || path.empty())
        return;
    AssetBrowserInternal::SetSingleSelection(*s_Instance->m_State, path);
    ImportSettingsPanel::SetInspectedAsset(path);
}

void AssetBrowserPanel::FocusAsset(const std::filesystem::path& path)
{
    if (!s_Instance || path.empty())
        return;
    auto& state = *s_Instance->m_State;
    std::filesystem::path parent = path.parent_path();
    if (!parent.empty() && std::filesystem::exists(parent))
    {
        AssetBrowserInternal::NavigateTo(state, parent);
        AssetBrowserInternal::RefreshAssets(state, parent);
        AssetBrowserInternal::SetSingleSelection(state, path);
    }
    s_Instance->Open();
}

void AssetBrowserPanel::Reset(const std::filesystem::path& rootDirectory)
{
    if (s_Instance)
        AssetBrowserInternal::ResetState(*s_Instance->m_State, rootDirectory);
}

void AssetBrowserPanel::RequestRename(const std::filesystem::path& path)
{
    if (s_Instance)
        AssetBrowserInternal::BeginRenameForNew(*s_Instance->m_State, path);
}

void AssetBrowserPanel::RequestRefresh()
{
    if (!s_Instance)
        return;
    s_Instance->m_State->needsRefresh = true;
    s_Instance->m_State->searchResultsDirty = true;
    s_Instance->m_State->directoryTreeDirty = true;
}

void AssetBrowserPanel::Draw(Engine* engine, const std::filesystem::path& rootDirectory, AssetImportPipeline& importPipeline)
{
    if (!m_IsOpen)
        return;

    using namespace AssetBrowserInternal;
    AssetBrowserState& state = *m_State;
    const ThemeTokens& tokens = GetThemeTokens();

    state.folderDropTargets.clear();
    state.renameJustCommitted = false;

    bool rootChanged = !ArePathsEqual(rootDirectory, state.lastRootDirectory);
    bool currentInvalid = state.currentDirectory.empty() || !IsSubpathOf(state.currentDirectory, rootDirectory);

    if (!currentInvalid && ImGui::GetTime() >= state.nextExistsCheck)
    {
        state.nextExistsCheck = ImGui::GetTime() + 0.5;
        std::error_code ec;
        currentInvalid = !std::filesystem::exists(state.currentDirectory, ec);
    }

    if (rootChanged || currentInvalid)
        ResetState(state, rootDirectory);

    if (state.directoryTreeDirty)
    {
        state.directoryTree.clear();
        if (!rootDirectory.empty() && std::filesystem::exists(rootDirectory))
            BuildDirectoryTreeRecursive(rootDirectory, state.directoryTree);
        state.directoryTreeDirty = false;
    }

    if (!ImGui::Begin("Asset Browser", nullptr,
        ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoCollapse))
    {
        ImGui::End();
        return;
    }

    constexpr float leftPanelWidth = 200.0f;
    ImGui::Columns(2);
    ImGui::SetColumnWidth(0, leftPanelWidth);

    // Directory Tree
    ImGui::BeginChild("FoldersTree", ImVec2(0, 0), true);

    std::string rootName = rootDirectory.filename().string();
    if (rootName.empty()) rootName = "Assets";

    ImGuiTreeNodeFlags rootFlags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
    if (state.currentDirectory == rootDirectory)
        rootFlags |= ImGuiTreeNodeFlags_Selected;

    bool rootOpened = ImGui::TreeNodeEx("##rootFolderNode", rootFlags, "%s", rootName.c_str());
    state.folderDropTargets.push_back({ ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), rootDirectory });
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::filesystem::path srcPath(static_cast<const char*>(payload->Data));
            MoveAssetToDirectory(state, srcPath, rootDirectory);
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
        {
            entt::entity e = *static_cast<const entt::entity*>(payload->Data);
            SaveEntityAsPrefabInDirectory(state, engine, e, rootDirectory);
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        NavigateTo(state, rootDirectory);

    if (rootOpened)
    {
        RenderDirectoryRecursiveCached(state, engine, state.directoryTree);
        ImGui::TreePop();
    }

    ImGui::EndChild();
    ImGui::NextColumn();

    // Navigation Area
    ImGui::BeginChild("FilesContainer", ImVec2(0, 0), true);

    {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 4.0f));

        ImTextureID backIcon = (ImTextureID)(intptr_t)IconLibrary::Get().GetIcon(EditorIcon::ArrowBack).GetID();
        ImTextureID fwdIcon = (ImTextureID)(intptr_t)IconLibrary::Get().GetIcon(EditorIcon::ArrowForward).GetID();
        ImTextureID upIcon = (ImTextureID)(intptr_t)IconLibrary::Get().GetIcon(EditorIcon::ArrowUp).GetID();
        const ImVec2 navIconSize(16.0f, 16.0f);
        const ImVec4 bgTrans(0.0f, 0.0f, 0.0f, 0.0f);

        bool canGoBack = (state.navHistoryIndex > 0);
        if (!canGoBack) ImGui::BeginDisabled();
        if (ImGui::ImageButton("##navBack", backIcon, navIconSize, ImVec2(0, 0), ImVec2(1, 1), bgTrans, tokens.Text))
            NavigateBack(state);
        if (!canGoBack) ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Back (Alt+Left)");

        ImGui::SameLine();
        bool canGoForward = (state.navHistoryIndex + 1 < static_cast<int>(state.navHistory.size()));
        if (!canGoForward) ImGui::BeginDisabled();
        if (ImGui::ImageButton("##navFwd", fwdIcon, navIconSize, ImVec2(0, 0), ImVec2(1, 1), bgTrans, tokens.Text))
            NavigateForward(state);
        if (!canGoForward) ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Forward (Alt+Right)");

        ImGui::SameLine();
        bool canGoUp = (state.currentDirectory != rootDirectory);
        if (!canGoUp) ImGui::BeginDisabled();
        if (ImGui::ImageButton("##navUp", upIcon, navIconSize, ImVec2(0, 0), ImVec2(1, 1), bgTrans, tokens.Text))
            NavigateUp(state, rootDirectory);
        if (!canGoUp) ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Up to parent folder (Alt+Up)");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        UpdateBreadcrumbs(state, rootDirectory, rootName);
        const auto& breadcrumbs = state.cachedBreadcrumbs;
        for (size_t i = 0; i < breadcrumbs.size(); ++i)
        {
            const auto& [label, path] = breadcrumbs[i];
            bool isCurrent = (i == breadcrumbs.size() - 1);

            if (isCurrent)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, tokens.AccentSubtle);
                ImGui::PushStyleColor(ImGuiCol_Text, tokens.AccentHover);
            }
            else
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, tokens.TextMuted);
            }

            std::string btnId = label + "##crumb_" + std::to_string(i);
            if (ImGui::Button(btnId.c_str(), ImVec2(0.0f, 24.0f)))
            {
                if (!isCurrent)
                    NavigateTo(state, path);
            }
            state.folderDropTargets.push_back({ ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), path });

            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                {
                    std::filesystem::path srcPath(static_cast<const char*>(payload->Data));
                    MoveAssetToDirectory(state, srcPath, path);
                }
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
                {
                    entt::entity e = *static_cast<const entt::entity*>(payload->Data);
                    SaveEntityAsPrefabInDirectory(state, engine, e, path);
                }
                ImGui::EndDragDropTarget();
            }

            ImGui::PopStyleColor(2);

            if (i + 1 < breadcrumbs.size())
            {
                ImGui::SameLine();
                ImGui::TextDisabled(">");
                ImGui::SameLine();
            }
        }

        const float searchWidth = 170.0f;
        const float refreshWidth = 58.0f;
        const float zoomWidth = 80.0f;
        const float totalRightWidth = searchWidth + refreshWidth + zoomWidth + 55.0f;
        const float availWidth = ImGui::GetContentRegionAvail().x;

        if (availWidth > totalRightWidth)
            ImGui::SameLine(ImGui::GetCursorPosX() + availWidth - totalRightWidth);
        else
            ImGui::SameLine();

        bool searchChanged = UI::DrawSearchInput("##AssetSearch", state.searchBuffer, sizeof(state.searchBuffer), "Search all assets...", searchWidth);

        ImGui::SameLine();
        if (ImGui::Button("Refresh", ImVec2(refreshWidth, 24.0f)))
        {
            state.needsRefresh = true;
            state.searchResultsDirty = true;
            state.directoryTreeDirty = true;
        }

        ImGui::SameLine();
        ImGui::TextDisabled("Zoom:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(zoomWidth);
        ImGui::SliderFloat("##ThumbnailSize", &state.thumbnailSize, 28.0f, 128.0f, "%.0f px");

        ImGui::PopStyleVar(3);

        if (state.needsRefresh)
            RefreshAssets(state, state.currentDirectory);

        const bool isSearchMode = (state.searchBuffer[0] != '\0');
        if (isSearchMode && (searchChanged || state.searchResultsDirty || state.lastSearchQuery != state.searchBuffer))
        {
            state.lastSearchQuery = state.searchBuffer;
            CollectSearchResultsRecursive(state, rootDirectory, state.searchBuffer);
        }
    }

    ImGui::Separator();

    const bool isSearchMode = (state.searchBuffer[0] != '\0');
    const auto& itemsToShow = isSearchMode ? state.searchItemResults : state.cachedItems;

    ThumbnailCache::Get().BeginFrame();
    ImGui::BeginChild("FilesGridArea", ImVec2(0.0f, -24.0f), false);
    RenderGridContent(state, engine, rootDirectory, importPipeline, itemsToShow, isSearchMode);
    ImGui::EndChild();
    ThumbnailCache::Get().EndFrame();

    ImGui::Separator();
    {
        if (isSearchMode)
            ImGui::TextDisabled("%d match%s in Assets", static_cast<int>(itemsToShow.size()), itemsToShow.size() == 1 ? "" : "es");
        else
            ImGui::TextDisabled("%d item%s", static_cast<int>(itemsToShow.size()), itemsToShow.size() == 1 ? "" : "s");

        if (!state.selectedPaths.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();
            if (state.selectedPaths.size() == 1)
            {
                std::string selName = state.selectedPaths[0].filename().string();
                if (state.selectedIsDir)
                {
                    ImGui::TextColored(tokens.AccentHover, "%s (Folder)", selName.c_str());
                }
                else
                {
                    ImGui::TextColored(tokens.AccentHover, "%s (%s)", selName.c_str(), FormatFileSize(state.selectedFileSize).c_str());
                }
            }
            else
            {
                uintmax_t totalSize = 0;
                for (const auto& p : state.selectedPaths)
                {
                    std::error_code ec;
                    if (!std::filesystem::is_directory(p, ec))
                        totalSize += std::filesystem::file_size(p, ec);
                }

                std::string info = std::to_string(state.selectedPaths.size()) + " items selected";
                if (totalSize > 0)
                    info += " (" + FormatFileSize(totalSize) + ")";
                ImGui::TextColored(tokens.AccentHover, "%s", info.c_str());
            }
        }
    }

    ImGui::EndChild();
    ImGui::End();

    DrawReimportWindow(state, importPipeline);
}

void AssetBrowserPanel::HandleFileDrop(FileDroppedEvent& event, AssetImportPipeline& importPipeline)
{
    if (!ProjectManager::IsProjectLoaded())
        return;

    auto& registry = AssetManager::Get().GetRegistry();
    std::filesystem::path targetDir = m_State->currentDirectory.empty()
        ? ProjectManager::GetAssetDirectory()
        : m_State->currentDirectory;

    if (!std::filesystem::exists(targetDir))
        return;

    std::vector<std::filesystem::path> droppedDestinations;
    bool anyCopied = false;
    for (const auto& rawPath : event.GetPaths())
    {
        std::filesystem::path src(rawPath);
        std::error_code ec;
        if (!std::filesystem::exists(src, ec))
            continue;

        if (src.filename().empty() && src.has_parent_path())
            src = src.parent_path();

        std::filesystem::path dst = targetDir / src.filename();

        if (std::filesystem::is_directory(src, ec))
        {
            if (std::filesystem::equivalent(src, dst, ec))
                continue;

            std::error_code canonEc;
            auto canonSrc = std::filesystem::weakly_canonical(src, canonEc);
            auto canonDst = std::filesystem::weakly_canonical(dst, canonEc);
            if (!canonEc)
            {
                auto rel = canonDst.lexically_relative(canonSrc);
                if (!rel.empty() && rel.native().rfind(L"..", 0) != 0)
                    continue;
            }

            std::filesystem::copy(
                src,
                dst,
                std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
                ec);
            if (!ec)
            {
                anyCopied = true;
                for (const auto& entry : std::filesystem::recursive_directory_iterator(
                    dst, std::filesystem::directory_options::skip_permission_denied, ec))
                {
                    if (ec)
                        break;
                    if (!entry.is_regular_file(ec))
                        continue;

                    const auto& entryPath = entry.path();
                    if (entryPath.extension() == ".rmeta")
                        continue;
                    if (entryPath.string().find(".cache") != std::string::npos)
                        continue;

                    droppedDestinations.push_back(entryPath);
                }
            }
        }
        else
        {
            std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
            if (!ec)
            {
                anyCopied = true;
                droppedDestinations.push_back(std::move(dst));
            }
        }
    }

    if (!droppedDestinations.empty())
        AssetImportModal::StartImportFiles(importPipeline, std::move(droppedDestinations));
    else if (anyCopied)
        AssetBrowserPanel::RequestRefresh();
}

} // namespace rv
