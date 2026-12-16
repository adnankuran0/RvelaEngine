#pragma once

#include "AssetBrowserPanel.h"
#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include <filesystem>
#include <string>
#include <vector>
#include <utility>

namespace rv {

struct ReimportWindowState
{
    bool open = false;
    std::filesystem::path path;
};

struct FolderDropTarget
{
    ImRect rect;
    std::filesystem::path path;
};

struct DirNode
{
    std::string name;
    std::filesystem::path path;
    std::vector<DirNode> children;
};

struct BrowserItem
{
    std::filesystem::path path;
    std::string filename;
    std::string stem;
    std::string extension;
    std::string relativeFolder;
    bool isDirectory = false;
    bool isSubAsset = false;
    int subAssetCount = 0;
    uintmax_t fileSize = 0;
    ImTextureID icon = 0;
};

struct AssetBrowserState
{
    ReimportWindowState reimportState;
    std::vector<FolderDropTarget> folderDropTargets;

    std::filesystem::path lastRootDirectory;
    std::filesystem::path currentDirectory;

    std::filesystem::path selectedItemPath;
    bool selectedIsDir = false;
    uintmax_t selectedFileSize = 0;
    std::vector<std::filesystem::path> selectedPaths;
    int lastSelectedIndex = -1;

    bool isBoxSelecting = false;
    ImVec2 boxSelectStartPos{ 0.0f, 0.0f };
    ImVec2 boxSelectStartScroll{ 0.0f, 0.0f };
    ImVec2 boxSelectStartWindowPos{ 0.0f, 0.0f };
    bool boxSelectCtrl = false;
    bool boxSelectShift = false;
    std::vector<std::filesystem::path> preBoxSelectedPaths;
    bool deselectOthersOnMouseRelease = false;
    int deselectTargetIndex = -1;
    double nextExistsCheck = 0.0;

    std::vector<std::filesystem::path> navHistory;
    int navHistoryIndex = -1;

    char searchBuffer[256] = "";
    std::string lastSearchQuery;
    std::vector<BrowserItem> cachedItems;
    std::vector<BrowserItem> searchItemResults;
    std::vector<DirNode> directoryTree;

    bool needsRefresh = true;
    bool searchResultsDirty = true;
    bool directoryTreeDirty = true;
    bool breadcrumbsDirty = true;
    std::vector<std::pair<std::string, std::filesystem::path>> cachedBreadcrumbs;
    float thumbnailSize = 48.0f;

    bool renamingActive = false;
    bool renameJustCommitted = false;
    std::filesystem::path renamingPath;
    char renameBuffer[256] = "";
    std::string renameExtension;

    std::vector<std::filesystem::path> clipboardPaths;
    bool clipboardIsCut = false;
};

namespace AssetBrowserInternal {

bool IsModelFile(const std::filesystem::path& path);
bool ArePathsEqual(const std::filesystem::path& p1, const std::filesystem::path& p2);
bool IsSubpathOf(const std::filesystem::path& child, const std::filesystem::path& parent);
bool IsSelected(const AssetBrowserState& state, const std::filesystem::path& path);
void ClearSelection(AssetBrowserState& state);
void SetSingleSelection(AssetBrowserState& state, const std::filesystem::path& path);
void ResetState(AssetBrowserState& state, const std::filesystem::path& rootDirectory);
std::string FormatFileSize(uintmax_t bytes);
bool IsEditorSupportEntry(const std::filesystem::path& path, bool isDirectory);

// Navigation & Tree (AssetBrowserTree.cpp)
void NavigateTo(AssetBrowserState& state, const std::filesystem::path& path);
void NavigateBack(AssetBrowserState& state);
void NavigateForward(AssetBrowserState& state);
void NavigateUp(AssetBrowserState& state, const std::filesystem::path& rootDirectory);
void BuildDirectoryTreeRecursive(const std::filesystem::path& path, std::vector<DirNode>& out);
void RenderDirectoryRecursiveCached(AssetBrowserState& state, Engine* engine, const std::vector<DirNode>& nodes);
void UpdateBreadcrumbs(AssetBrowserState& state, const std::filesystem::path& rootDirectory, const std::string& rootName);

// Actions & Context Menus (AssetBrowserActions.cpp)
void DrawReimportWindow(AssetBrowserState& state, AssetImportPipeline& importPipeline);
void DeleteSelectedPathsWithMeta(AssetBrowserState& state);
void DeletePathWithMeta(AssetBrowserState& state, const std::filesystem::path& path);
void CopySelectedAssetsToClipboard(AssetBrowserState& state, bool isCut = false);
void PasteClipboardAssets(AssetBrowserState& state, const std::filesystem::path& targetDir);
void DuplicateSelectedAssets(AssetBrowserState& state);
bool MoveAssetToDirectory(AssetBrowserState& state, const std::filesystem::path& sourcePath, const std::filesystem::path& targetDir);
bool SaveEntityAsPrefabInDirectory(AssetBrowserState& state, Engine* engine, entt::entity entity, const std::filesystem::path& targetDir);
void BeginRenameForNew(AssetBrowserState& state, const std::filesystem::path& path);
std::filesystem::path MakeUniquePath(const std::filesystem::path& dir, const std::string& baseName, const std::string& ext);
void RenamePathWithMeta(AssetBrowserState& state, const std::filesystem::path& oldPath, const std::string& newName);
void OpenBrowserItem(AssetBrowserState& state, const BrowserItem& item, Engine* engine);
void DrawBackgroundContextMenu(AssetBrowserState& state, Engine* engine, const std::filesystem::path& currentDir);
void DrawItemContextMenu(AssetBrowserState& state, const std::filesystem::path& itemPath, AssetImportPipeline& importPipeline);

// Grid & Search (AssetBrowserGrid.cpp)
ImTextureID ResolveFileIcon(const std::string& extension, bool isDirectory);
void RefreshAssets(AssetBrowserState& state, const std::filesystem::path& directory);
void CollectSearchResultsRecursive(AssetBrowserState& state, const std::filesystem::path& rootDirectory, std::string_view query);
void RenderGridContent(AssetBrowserState& state, Engine* engine, const std::filesystem::path& rootDirectory, AssetImportPipeline& importPipeline, const std::vector<BrowserItem>& itemsToShow, bool isSearchMode);

} // namespace AssetBrowserInternal

} // namespace rv
