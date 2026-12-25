#include "editorpch.h"
#include "Core/Path.h"
#include "AssetBrowserState.h"
#include "Core/Engine.h"
#include "GUI/Style.h"
#include "ThumbnailCache.h"
#include <algorithm>

namespace rv::AssetBrowserInternal {
void NavigateTo(AssetBrowserState& state, const std::filesystem::path& path)
{
    if (path.empty()) return;
    if (state.currentDirectory == path) return;
    ThumbnailCache::Get().OnDirectoryChanged();

    if (state.navHistoryIndex >= 0 && state.navHistoryIndex + 1 < (int)state.navHistory.size())
    {
        state.navHistory.erase(state.navHistory.begin() + state.navHistoryIndex + 1, state.navHistory.end());
    }

    state.navHistory.push_back(path);
    state.navHistoryIndex = (int)state.navHistory.size() - 1;
    state.currentDirectory = path;
    state.searchBuffer[0] = '\0';
    ClearSelection(state);
    state.needsRefresh = true;
    state.breadcrumbsDirty = true;
}

void NavigateBack(AssetBrowserState& state)
{
    if (state.navHistoryIndex > 0)
    {
        ThumbnailCache::Get().OnDirectoryChanged();
        state.navHistoryIndex--;
        state.currentDirectory = state.navHistory[state.navHistoryIndex];
        state.searchBuffer[0] = '\0';
        ClearSelection(state);
        state.needsRefresh = true;
        state.breadcrumbsDirty = true;
    }
}

void NavigateForward(AssetBrowserState& state)
{
    if (state.navHistoryIndex + 1 < (int)state.navHistory.size())
    {
        ThumbnailCache::Get().OnDirectoryChanged();
        state.navHistoryIndex++;
        state.currentDirectory = state.navHistory[state.navHistoryIndex];
        state.searchBuffer[0] = '\0';
        ClearSelection(state);
        state.needsRefresh = true;
        state.breadcrumbsDirty = true;
    }
}

void NavigateUp(AssetBrowserState& state, const std::filesystem::path& rootDirectory)
{
    if (state.currentDirectory != rootDirectory && state.currentDirectory.has_parent_path())
    {
        auto parent = state.currentDirectory.parent_path();
        if (IsSubpathOf(parent, rootDirectory))
            NavigateTo(state, parent);
        else
            NavigateTo(state, rootDirectory);
    }
}


void BuildDirectoryTreeRecursive(const std::filesystem::path& path, std::vector<DirNode>& out)
{
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(path, ec))
    {
        if (ec || !entry.is_directory() || IsEditorSupportEntry(entry.path(), true))
            continue;

        DirNode node;
        node.name = entry.path().filename().string();
        node.path = entry.path();

        BuildDirectoryTreeRecursive(entry.path(), node.children);
        out.emplace_back(std::move(node));
    }
}

void RenderDirectoryRecursiveCached(AssetBrowserState& state, Engine* engine, const std::vector<DirNode>& nodes)
{
    for (const auto& node : nodes)
    {
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (node.path == state.currentDirectory)
            flags |= ImGuiTreeNodeFlags_Selected;
        if (node.children.empty())
            flags |= ImGuiTreeNodeFlags_Leaf;

        bool opened = ImGui::TreeNodeEx(node.path.string().c_str(), flags, "%s", node.name.c_str());
        state.folderDropTargets.push_back({ ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), node.path });

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
            {
                std::filesystem::path srcPath((const char*)payload->Data);
                MoveAssetToDirectory(state, srcPath, node.path);
            }
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
            {
                entt::entity e = *(const entt::entity*)payload->Data;
                SaveEntityAsPrefabInDirectory(state, engine, e, node.path);
            }
            ImGui::EndDragDropTarget();
        }

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            NavigateTo(state, node.path);
        }

        std::string treePopupId = "##TreeMenu_" + node.path.string();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        {
            ImGui::OpenPopup(treePopupId.c_str());
        }

        if (ImGui::BeginPopup(treePopupId.c_str()))
        {
            ImGui::TextDisabled("%s", node.name.c_str());
            ImGui::Separator();
            if (ImGui::MenuItem("New Folder"))
            {
                auto newPath = MakeUniquePath(node.path, "New Folder", "");
                std::error_code ec;
                std::filesystem::create_directory(newPath, ec);
                if (!ec)
                {
                    NavigateTo(state, node.path);
                    BeginRenameForNew(state, newPath);
                }
            }
            if (ImGui::MenuItem("Open in Explorer"))
            {
                std::string cmd = "explorer \"" + node.path.string() + "\"";
                std::system(cmd.c_str());
            }
            if (ImGui::MenuItem("Delete Folder"))
            {
                DeletePathWithMeta(state, node.path);
            }
            ImGui::EndPopup();
        }

        if (opened)
        {
            if (!node.children.empty())
                RenderDirectoryRecursiveCached(state, engine, node.children);
            ImGui::TreePop();
        }
    }
}

void UpdateBreadcrumbs(AssetBrowserState& state, const std::filesystem::path& rootDirectory, const std::string& rootName)
{
    if (!state.breadcrumbsDirty)
        return;

    state.cachedBreadcrumbs.clear();
    state.cachedBreadcrumbs.push_back({ rootName, rootDirectory });

    std::error_code ec;
    auto relPath = std::filesystem::relative(state.currentDirectory, rootDirectory, ec);
    if (!ec && !relPath.empty() && relPath != ".")
    {
        std::filesystem::path accum = rootDirectory;
        for (const auto& part : relPath)
        {
            accum /= part;
            state.cachedBreadcrumbs.push_back({ part.string(), accum });
        }
    }
    state.breadcrumbsDirty = false;
}
} // namespace rv::AssetBrowserInternal



