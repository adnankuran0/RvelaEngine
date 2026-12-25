#include "editorpch.h"
#include "Core/Path.h"
#include "AssetBrowserState.h"
#include "Asset/AssetMeta.h"
#include "Core/Engine.h"
#include "EditorUtils.h"
#include "GUI/Style.h"
#include "ImportSettingsPanel.h"
#include "MaterialEditorPanel.h"
#include "Render/IconLibrary.h"
#include "ThumbnailCache.h"
#include <algorithm>
#include <cctype>

namespace rv::AssetBrowserInternal {

namespace {

void SyncMaterialEditorFromSelection(const AssetBrowserState& state)
{
    if (state.selectedPaths.empty())
        return;

    std::vector<AssetUUID> uuids;
    uuids.reserve(state.selectedPaths.size());
    for (const auto& p : state.selectedPaths)
    {
        if (std::filesystem::is_directory(p) || p.extension() != ".rmat")
            return;
        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(p.string());
        if (!uuid.IsValid())
            return;
        uuids.push_back(uuid);
    }

    if (!uuids.empty())
        MaterialEditorPanel::SetMaterials(uuids);
}

std::string ToLowerCopy(std::string_view sv)
{
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::pair<std::string, std::string> SplitFileNameTwoLines(const std::string& name, float maxWidth)
{
    if (ImGui::CalcTextSize(name.c_str()).x <= maxWidth)
        return { name, "" };

    size_t bestSplit = 0;
    for (size_t i = 1; i < name.size(); ++i)
    {
        if (ImGui::CalcTextSize(name.substr(0, i).c_str()).x > maxWidth)
            break;

        char c = name[i];
        char prev = name[i - 1];
        if (prev == '.' || prev == '_' || prev == '-' || prev == ' ' || (std::isupper(static_cast<unsigned char>(c)) && !std::isupper(static_cast<unsigned char>(prev))))
        {
            bestSplit = i;
        }
    }

    if (bestSplit == 0)
    {
        for (size_t i = 1; i < name.size(); ++i)
        {
            if (ImGui::CalcTextSize(name.substr(0, i).c_str()).x > maxWidth)
            {
                bestSplit = (i > 1) ? (i - 1) : 1;
                break;
            }
        }
    }

    std::string line1 = name.substr(0, bestSplit);
    std::string line2 = name.substr(bestSplit);

    if (ImGui::CalcTextSize(line2.c_str()).x > maxWidth)
    {
        while (line2.size() > 3 && ImGui::CalcTextSize((line2 + "...").c_str()).x > maxWidth)
            line2.pop_back();
        line2 += "...";
    }

    return { line1, line2 };
}

} // namespace

ImTextureID ResolveFileIcon(const std::string& extension, bool isDirectory)
{
    auto& lib = IconLibrary::Get();
    if (isDirectory) return lib.GetIcon(EditorIcon::Folder).GetID();
    if (extension == ".rscene") return lib.GetIcon(EditorIcon::Scene).GetID();
    if (extension == ".rprefab") return lib.GetIcon(EditorIcon::Prefab).GetID();
    if (extension == ".rtex" || extension == ".png" || extension == ".jpeg" ||
        extension == ".jpg" || extension == ".tga" || extension == ".hdr" || extension == ".Texture")
        return lib.GetIcon(EditorIcon::Texture).GetID();
    if (extension == ".mp3" || extension == ".ogg" || extension == ".wav" || extension == ".Audio")
        return lib.GetIcon(EditorIcon::Audio).GetID();
    if (extension == ".rmat" || extension == ".Material") return lib.GetIcon(EditorIcon::Material).GetID();
    if (extension == ".rmesh" || extension == ".glb" || extension == ".fbx" || extension == ".obj" || extension == ".gltf" || extension == ".Mesh" || extension == ".rterrain")
        return lib.GetIcon(EditorIcon::Mesh).GetID();
    if (extension == ".ranimlib" || extension == ".Animation") return lib.GetIcon(EditorIcon::AnimLib).GetID();
    if (extension == ".rskmesh" || extension == ".SkeletalMesh") return lib.GetIcon(EditorIcon::Skinned).GetID();
    if (extension == ".rskeleton" || extension == ".Skeleton") return lib.GetIcon(EditorIcon::Skeleton).GetID();
    if (extension == ".rshader" || extension == ".glsl")
        return lib.GetIcon(EditorIcon::Shader).GetID();
    if (extension == ".lua")
        return lib.GetIcon(EditorIcon::Script).GetID();

    return lib.GetIcon(EditorIcon::Script).GetID();
}

void RefreshAssets(AssetBrowserState& state, const std::filesystem::path& directory)
{
    state.cachedItems.clear();
    state.cachedItems.reserve(128);

    try
    {
        if (IsModelFile(directory))
        {
            auto metaPath = AssetMeta::GetMetaPath(directory);
            AssetMeta meta;
            if (meta.LoadFromFile(metaPath))
            {
                for (const auto& sub : meta.subAssets)
                {
                    if (!sub.uuid.IsValid()) continue;
                    BrowserItem item;
                    item.path = directory.string() + "#" + sub.uuid.ToString();
                    item.filename = sub.name.empty() ? (sub.type + "_" + std::to_string(sub.index)) : sub.name;
                    item.stem = item.filename;
                    item.extension = "." + sub.type;
                    item.isDirectory = false;
                    item.isSubAsset = true;
                    item.fileSize = 0;
                    item.icon = ResolveFileIcon(item.extension, false);
                    state.cachedItems.emplace_back(std::move(item));
                }
            }
            state.needsRefresh = false;
            return;
        }

        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(directory, ec))
        {
            if (ec) break;
            const bool isDir = entry.is_directory();
            if (IsEditorSupportEntry(entry.path(), isDir))
                continue;

            auto ext = entry.path().extension().string();
            if (!isDir && ext == ".rmeta")
                continue;

            BrowserItem item;
            item.path = entry.path();
            item.filename = entry.path().filename().string();
            item.stem = entry.path().stem().string();
            item.extension = ext;
            item.isDirectory = isDir;
            item.fileSize = isDir ? 0 : entry.file_size(ec);
            item.icon = ResolveFileIcon(ext, isDir);

            if (!isDir && IsModelFile(entry.path()))
            {
                auto metaPath = AssetMeta::GetMetaPath(entry.path());
                AssetMeta meta;
                if (meta.LoadFromFile(metaPath))
                    item.subAssetCount = static_cast<int>(meta.subAssets.size());
            }

            state.cachedItems.emplace_back(std::move(item));
        }

        std::stable_sort(state.cachedItems.begin(), state.cachedItems.end(),
            [](const BrowserItem& a, const BrowserItem& b)
            {
                if (a.isDirectory != b.isDirectory)
                    return a.isDirectory > b.isDirectory;
                return a.filename < b.filename;
            });
    }
    catch (...) {}

    state.selectedPaths.erase(
        std::remove_if(state.selectedPaths.begin(), state.selectedPaths.end(),
            [](const std::filesystem::path& p) {
                std::error_code ec;
                std::string pStr = p.string();
                size_t hashPos = pStr.find('#');
                if (hashPos != std::string::npos)
                    return !std::filesystem::exists(pStr.substr(0, hashPos), ec);
                return !std::filesystem::exists(p, ec);
            }),
        state.selectedPaths.end()
    );

    if (!IsSelected(state, state.selectedItemPath))
        state.selectedItemPath = state.selectedPaths.empty() ? std::filesystem::path() : state.selectedPaths.back();

    if (!state.selectedItemPath.empty())
    {
        for (size_t i = 0; i < state.cachedItems.size(); ++i)
        {
            if (state.cachedItems[i].path == state.selectedItemPath)
            {
                state.selectedIsDir = state.cachedItems[i].isDirectory;
                state.selectedFileSize = state.cachedItems[i].fileSize;
                state.lastSelectedIndex = static_cast<int>(i);
                break;
            }
        }
    }

    state.needsRefresh = false;
    state.searchResultsDirty = true;
}

void CollectSearchResultsRecursive(AssetBrowserState& state, const std::filesystem::path& rootDirectory, std::string_view query)
{
    state.searchItemResults.clear();
    if (query.empty() || rootDirectory.empty())
        return;

    std::string queryLower = ToLowerCopy(query);
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(rootDirectory, ec);
         !ec && it != std::filesystem::recursive_directory_iterator();
         it.increment(ec))
    {
        const bool isDir = it->is_directory(ec);
        const auto& p = it->path();
        if (IsEditorSupportEntry(p, isDir))
        {
            if (isDir)
                it.disable_recursion_pending();
            continue;
        }

        std::string ext = p.extension().string();
        if (!isDir && ext == ".rmeta")
            continue;

        std::string filename = p.filename().string();
        if (ToLowerCopy(filename).find(queryLower) == std::string::npos)
            continue;

        BrowserItem item;
        item.path = p;
        item.filename = std::move(filename);
        item.stem = p.stem().string();
        item.extension = std::move(ext);
        item.isDirectory = isDir;
        item.fileSize = isDir ? 0 : it->file_size(ec);
        item.icon = ResolveFileIcon(item.extension, isDir);

        std::filesystem::path relParent = p.parent_path().lexically_relative(rootDirectory);
        if (!relParent.empty() && relParent != ".")
            item.relativeFolder = relParent.generic_string();

        if (!isDir && IsModelFile(p))
        {
            AssetMeta meta;
            if (meta.LoadFromFile(AssetMeta::GetMetaPath(p)))
                item.subAssetCount = static_cast<int>(meta.subAssets.size());
        }

        state.searchItemResults.emplace_back(std::move(item));
    }

    std::stable_sort(state.searchItemResults.begin(), state.searchItemResults.end(),
        [](const BrowserItem& a, const BrowserItem& b)
        {
            if (a.isDirectory != b.isDirectory)
                return a.isDirectory > b.isDirectory;
            return a.filename < b.filename;
        });

    state.searchResultsDirty = false;
}

void RenderGridContent(
    AssetBrowserState& state,
    Engine* engine,
    const std::filesystem::path& rootDirectory,
    AssetImportPipeline& importPipeline,
    const std::vector<BrowserItem>& itemsToShow,
    bool isSearchMode)
{
    const ThemeTokens& tokens = GetThemeTokens();
    ImGuiIO& io = ImGui::GetIO();

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && io.KeyCtrl)
    {
        float wheel = io.MouseWheel;
        if (wheel != 0.0f)
            state.thumbnailSize = std::clamp(state.thumbnailSize + wheel * 6.0f, 28.0f, 128.0f);
    }

    const float thumbnailSize = state.thumbnailSize;
    const float lineHeight = ImGui::GetTextLineHeight();
    const float cardWidth = std::round(std::max(thumbnailSize + 28.0f, 84.0f));
    const float padTop = 6.0f;
    const float padLabel = 4.0f;
    const float searchExtraH = isSearchMode ? 14.0f : 0.0f;
    const float cardHeight = thumbnailSize + padTop + padLabel + lineHeight * 2.0f + 8.0f + searchExtraH;
    const float cardSpacing = 8.0f;

    const float scrollY = ImGui::GetScrollY();
    const float windowVisibleHeight = ImGui::GetWindowHeight();
    const float clipMinY = scrollY - cardHeight;
    const float clipMaxY = scrollY + windowVisibleHeight + cardHeight;
    const ImVec2 childScreenPos = ImGui::GetCursorScreenPos();

    bool isDraggingBox = state.isBoxSelecting && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f);

    if (isDraggingBox)
    {
        const float autoScrollMargin = 25.0f;
        const float autoScrollSpeed = 8.0f;
        const float winMinY = ImGui::GetWindowPos().y;
        const float winMaxY = winMinY + windowVisibleHeight;

        if (io.MousePos.y < winMinY + autoScrollMargin && ImGui::GetScrollY() > 0.0f)
            ImGui::SetScrollY(std::max(0.0f, ImGui::GetScrollY() - autoScrollSpeed));
        else if (io.MousePos.y > winMaxY - autoScrollMargin && ImGui::GetScrollY() < ImGui::GetScrollMaxY())
            ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), ImGui::GetScrollY() + autoScrollSpeed));
    }

    ImVec2 boxStartScreen(
        childScreenPos.x + state.boxSelectStartPos.x,
        childScreenPos.y + state.boxSelectStartPos.y
    );
    ImVec2 boxMin = ImMin(boxStartScreen, io.MousePos);
    ImVec2 boxMax = ImMax(boxStartScreen, io.MousePos);

    std::vector<std::filesystem::path> currentFrameSelected;
    if (isDraggingBox)
        currentFrameSelected.reserve(itemsToShow.size());

    for (size_t i = 0; i < itemsToShow.size(); ++i)
    {
        const auto& item = itemsToShow[i];
        ImGui::PushID(item.path.string().c_str());

        ImGui::BeginGroup();

        const ImVec2 cellPos = ImGui::GetCursorScreenPos();
        const float itemRelativeY = cellPos.y - childScreenPos.y;
        const bool isRenamingThisItem = (state.renamingActive && state.renamingPath == item.path);
        if (isRenamingThisItem)
            ImGui::SetScrollHereY(0.5f);

        const bool isVisible = isRenamingThisItem || (itemRelativeY >= clipMinY && itemRelativeY <= clipMaxY);

        const ImVec2 cardMin = cellPos;
        const ImVec2 cardMax = ImVec2(cellPos.x + cardWidth, cellPos.y + cardHeight);

        bool inBox = false;
        if (isDraggingBox)
        {
            inBox = (boxMin.x <= cardMax.x && boxMax.x >= cardMin.x &&
                     boxMin.y <= cardMax.y && boxMax.y >= cardMin.y);
        }

        bool isSelected = false;
        if (isDraggingBox)
        {
            if (state.boxSelectCtrl || state.boxSelectShift)
            {
                bool wasPreSelected = std::find(state.preBoxSelectedPaths.begin(), state.preBoxSelectedPaths.end(), item.path) != state.preBoxSelectedPaths.end();
                isSelected = wasPreSelected || inBox;
            }
            else
            {
                isSelected = inBox;
            }

            if (isSelected)
                currentFrameSelected.push_back(item.path);
        }
        else
        {
            isSelected = IsSelected(state, item.path);
        }

        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0, 0, 0, 0));
        ImGui::Selectable("##card", isSelected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(cardWidth, cardHeight));
        ImGui::PopStyleColor(3);

        if (!isVisible)
        {
            ImGui::EndGroup();
            ImGui::PopID();

            if (i + 1 < itemsToShow.size())
            {
                const float lastRight = ImGui::GetItemRectMax().x;
                const float nextRight = lastRight + cardSpacing + cardWidth;
                const float windowMaxX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
                if (nextRight <= windowMaxX)
                    ImGui::SameLine(0.0f, cardSpacing);
            }
            continue;
        }

        const bool isItemHovered = ImGui::IsItemHovered();
        bool isClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        const bool isRightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
        const bool isDoubleClicked = isItemHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

        if (state.isBoxSelecting)
            isClicked = false;

        ImTextureID thumb = 0;
        if (!item.isDirectory && IsSupportedThumbnailAsset(item.path))
            thumb = ThumbnailCache::Get().GetThumbnail(item.path);

        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
        {
            state.deselectOthersOnMouseRelease = false;
            auto pathStr = item.path.string();
            ImGui::SetDragDropPayload("ASSET_PATH", pathStr.c_str(), pathStr.size() + 1);
            ImTextureID dragIcon = (thumb != 0) ? thumb : item.icon;
            if (dragIcon)
            {
                ImGui::Image(dragIcon, ImVec2(20.0f, 20.0f));
                ImGui::SameLine();
            }
            if (state.selectedPaths.size() > 1 && IsSelected(state, item.path))
            {
                std::string dragLabel = item.filename + " (+" + std::to_string(state.selectedPaths.size() - 1) + " items)";
                ImGui::TextUnformatted(dragLabel.c_str());
            }
            else
            {
                ImGui::TextUnformatted(item.filename.c_str());
            }
            ImGui::EndDragDropSource();
        }

        if (item.isDirectory)
        {
            state.folderDropTargets.push_back({ ImRect(cardMin, cardMax), item.path });
            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                {
                    std::filesystem::path srcPath(static_cast<const char*>(payload->Data));
                    MoveAssetToDirectory(state, srcPath, item.path);
                }
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
                {
                    entt::entity e = *static_cast<const entt::entity*>(payload->Data);
                    SaveEntityAsPrefabInDirectory(state, engine, e, item.path);
                }
                ImGui::EndDragDropTarget();
            }
        }

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const ImVec4 typeColor = item.isDirectory ? tokens.AssetFolder : GetAssetExtensionColor(item.extension);

        // Card background + border
        if (isSelected)
        {
            ImU32 fillCol = ImGui::ColorConvertFloat4ToU32(tokens.AccentSubtle);
            ImU32 borderCol = ImGui::ColorConvertFloat4ToU32(tokens.Accent);
            drawList->AddRectFilled(cardMin, cardMax, fillCol, 6.0f);
            drawList->AddRect(cardMin, cardMax, borderCol, 6.0f, 0, 1.5f);
        }
        else if (isItemHovered)
        {
            drawList->AddRectFilled(cardMin, cardMax, ImGui::ColorConvertFloat4ToU32(tokens.Surface1), 6.0f);
            drawList->AddRect(cardMin, cardMax, ImGui::ColorConvertFloat4ToU32(tokens.Border), 6.0f, 0, 1.0f);
        }
        else
        {
            drawList->AddRectFilled(cardMin, cardMax, ImGui::ColorConvertFloat4ToU32(tokens.Surface0), 6.0f);
            drawList->AddRect(cardMin, cardMax, ImGui::ColorConvertFloat4ToU32(tokens.BorderSubtle), 6.0f, 0, 1.0f);
        }

        // Bottom asset type color stripe
        if (!item.isDirectory || isSelected || isItemHovered)
        {
            ImVec4 stripeCol = typeColor;
            stripeCol.w = isSelected ? 0.95f : 0.75f;
            drawList->AddRectFilled(
                ImVec2(cardMin.x + 4.0f, cardMax.y - 3.0f),
                ImVec2(cardMax.x - 4.0f, cardMax.y),
                ImGui::ColorConvertFloat4ToU32(stripeCol),
                1.5f);
        }

        // Draw Icon Centered
        const float iconPosX = cellPos.x + (cardWidth - thumbnailSize) * 0.5f;
        const float iconPosY = cellPos.y + padTop;
        if (thumb != 0)
        {
            drawList->AddRectFilled(ImVec2(iconPosX, iconPosY), ImVec2(iconPosX + thumbnailSize, iconPosY + thumbnailSize),
                ImGui::ColorConvertFloat4ToU32(tokens.Crust), 4.0f);
            drawList->AddImage(thumb, ImVec2(iconPosX, iconPosY), ImVec2(iconPosX + thumbnailSize, iconPosY + thumbnailSize));
            drawList->AddRect(ImVec2(iconPosX, iconPosY), ImVec2(iconPosX + thumbnailSize, iconPosY + thumbnailSize),
                ImGui::ColorConvertFloat4ToU32(tokens.BorderSubtle), 4.0f);
        }
        else if (item.icon)
        {
            drawList->AddImage(item.icon, ImVec2(iconPosX, iconPosY), ImVec2(iconPosX + thumbnailSize, iconPosY + thumbnailSize));
        }

        // Rename or File Label
        const float labelY = cellPos.y + padTop + thumbnailSize + padLabel;
        if (isRenamingThisItem)
        {
            ImGui::SetCursorScreenPos(ImVec2(cellPos.x + 2.0f, labelY));
            ImGui::SetNextItemWidth(cardWidth - 4.0f);
            ImGui::SetKeyboardFocusHere();
            if (ImGui::InputText("##renameInput", state.renameBuffer, sizeof(state.renameBuffer),
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll))
            {
                RenamePathWithMeta(state, state.renamingPath, std::string(state.renameBuffer) + state.renameExtension);
                state.renamingActive = false;
                state.renameJustCommitted = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                state.renamingActive = false;
                SetSingleSelection(state, state.renamingPath);
            }
        }
        else
        {
            const float maxTextWidth = cardWidth - 8.0f;
            auto [line1, line2] = SplitFileNameTwoLines(item.filename, maxTextWidth);

            float text1Width = ImGui::CalcTextSize(line1.c_str()).x;
            float text1X = std::max(cellPos.x + 4.0f, cellPos.x + (cardWidth - text1Width) * 0.5f);
            ImU32 textCol = ImGui::ColorConvertFloat4ToU32(tokens.Text);
            ImU32 subTextCol = ImGui::ColorConvertFloat4ToU32(tokens.TextMuted);

            if (line2.empty())
            {
                drawList->AddText(ImVec2(text1X, labelY + (isSearchMode ? 0.0f : lineHeight * 0.25f)), textCol, line1.c_str());
            }
            else
            {
                drawList->AddText(ImVec2(text1X, labelY), textCol, line1.c_str());
                float text2Width = ImGui::CalcTextSize(line2.c_str()).x;
                float text2X = std::max(cellPos.x + 4.0f, cellPos.x + (cardWidth - text2Width) * 0.5f);
                drawList->AddText(ImVec2(text2X, labelY + lineHeight), subTextCol, line2.c_str());
            }

            if (isSearchMode && !item.relativeFolder.empty())
            {
                PushFont(EditorFont::Small);
                std::string folderTxt = item.relativeFolder;
                while (folderTxt.size() > 4 && ImGui::CalcTextSize(folderTxt.c_str()).x > maxTextWidth)
                    folderTxt.erase(0, 1);
                float fw = ImGui::CalcTextSize(folderTxt.c_str()).x;
                float fx = std::max(cellPos.x + 4.0f, cellPos.x + (cardWidth - fw) * 0.5f);
                drawList->AddText(ImVec2(fx, cardMax.y - 17.0f), subTextCol, folderTxt.c_str());
                PopFont();
            }
        }

        if (item.subAssetCount > 0)
        {
            std::string badgeText = std::to_string(item.subAssetCount);
            ImVec2 badgeTextSize = ImGui::CalcTextSize(badgeText.c_str());
            float badgeW = badgeTextSize.x + 8.0f;
            float badgeH = 16.0f;
            float badgeX = cellPos.x + cardWidth - badgeW - 3.0f;
            float badgeY = cellPos.y + 3.0f;
            drawList->AddRectFilled(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                ImGui::ColorConvertFloat4ToU32(tokens.Accent), 4.0f);
            drawList->AddText(ImVec2(badgeX + 4.0f, badgeY + 1.0f),
                ImGui::ColorConvertFloat4ToU32(GetSelectionTextColor()), badgeText.c_str());
        }

        if (isItemHovered)
        {
            if (item.subAssetCount > 0)
            {
                ImGui::SetTooltip("%s\nModel (%d sub-assets)\nDouble-click to view parts", item.filename.c_str(), item.subAssetCount);
            }
            else if (item.isSubAsset)
            {
                std::string typeName = item.extension.size() > 1 ? item.extension.substr(1) : "Sub-Asset";
                ImGui::SetTooltip("%s\n%s\nDrag to scene or inspector slot", item.filename.c_str(), typeName.c_str());
            }
            else if (isSearchMode && !item.relativeFolder.empty())
            {
                ImGui::SetTooltip("%s\nFolder: %s\n%s", item.filename.c_str(), item.relativeFolder.c_str(),
                    item.isDirectory ? "Folder" : FormatFileSize(item.fileSize).c_str());
            }
            else
            {
                ImGui::SetTooltip("%s\n%s", item.filename.c_str(),
                    item.isDirectory ? "Folder" : FormatFileSize(item.fileSize).c_str());
            }
        }

        if (isClicked)
        {
            if (state.renamingActive && item.path != state.renamingPath)
            {
                RenamePathWithMeta(state, state.renamingPath, std::string(state.renameBuffer) + state.renameExtension);
                state.renamingActive = false;
            }

            if (io.KeyCtrl)
            {
                auto it = std::find(state.selectedPaths.begin(), state.selectedPaths.end(), item.path);
                if (it != state.selectedPaths.end())
                {
                    state.selectedPaths.erase(it);
                    if (state.selectedItemPath == item.path)
                        state.selectedItemPath = state.selectedPaths.empty() ? std::filesystem::path() : state.selectedPaths.back();
                }
                else
                {
                    state.selectedPaths.push_back(item.path);
                    state.selectedItemPath = item.path;
                    state.selectedIsDir = item.isDirectory;
                    state.selectedFileSize = item.fileSize;
                }
                state.lastSelectedIndex = static_cast<int>(i);
                state.deselectOthersOnMouseRelease = false;
                SyncMaterialEditorFromSelection(state);
            }
            else if (io.KeyShift)
            {
                if (state.lastSelectedIndex >= 0 && state.lastSelectedIndex < static_cast<int>(itemsToShow.size()))
                {
                    int startIdx = std::min(state.lastSelectedIndex, static_cast<int>(i));
                    int endIdx = std::max(state.lastSelectedIndex, static_cast<int>(i));
                    state.selectedPaths.clear();
                    for (int k = startIdx; k <= endIdx; ++k)
                        state.selectedPaths.push_back(itemsToShow[k].path);
                }
                else
                {
                    state.selectedPaths.clear();
                    state.selectedPaths.push_back(item.path);
                    state.lastSelectedIndex = static_cast<int>(i);
                }
                state.selectedItemPath = item.path;
                state.selectedIsDir = item.isDirectory;
                state.selectedFileSize = item.fileSize;
                state.deselectOthersOnMouseRelease = false;
                if (!item.isDirectory)
                {
                    ImportSettingsPanel::SetInspectedAsset(item.path);
                    SyncMaterialEditorFromSelection(state);
                }
            }
            else
            {
                if (!IsSelected(state, item.path))
                {
                    state.selectedPaths.clear();
                    state.selectedPaths.push_back(item.path);
                    state.selectedItemPath = item.path;
                    state.selectedIsDir = item.isDirectory;
                    state.selectedFileSize = item.fileSize;
                    state.lastSelectedIndex = static_cast<int>(i);
                    state.deselectOthersOnMouseRelease = false;
                    if (!item.isDirectory)
                        ImportSettingsPanel::SetInspectedAsset(item.path);
                    SyncMaterialEditorFromSelection(state);
                }
                else
                {
                    if (state.selectedPaths.size() > 1)
                    {
                        state.deselectOthersOnMouseRelease = true;
                        state.deselectTargetIndex = static_cast<int>(i);
                    }
                    else
                    {
                        state.lastSelectedIndex = static_cast<int>(i);
                    }
                }
            }
        }

        if (isRightClicked)
        {
            if (!IsSelected(state, item.path))
            {
                state.selectedPaths.clear();
                state.selectedPaths.push_back(item.path);
                state.selectedItemPath = item.path;
                state.selectedIsDir = item.isDirectory;
                state.selectedFileSize = item.fileSize;
                state.lastSelectedIndex = static_cast<int>(i);
            }
            else
            {
                state.selectedItemPath = item.path;
                state.selectedIsDir = item.isDirectory;
                state.selectedFileSize = item.fileSize;
            }
            ImGui::OpenPopup(("##ItemMenu_" + item.filename).c_str());
        }
        DrawItemContextMenu(state, item.path, importPipeline);

        if (isDoubleClicked)
            OpenBrowserItem(state, item, engine);

        ImGui::EndGroup();
        ImGui::PopID();

        if (i + 1 < itemsToShow.size())
        {
            const float lastRight = ImGui::GetItemRectMax().x;
            const float nextRight = lastRight + cardSpacing + cardWidth;
            const float windowMaxX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            if (nextRight <= windowMaxX)
                ImGui::SameLine(0.0f, cardSpacing);
        }
        else
        {
            const float lastRight = ImGui::GetItemRectMax().x;
            const float windowMaxX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            float remainingRowWidth = windowMaxX - lastRight - cardSpacing;
            if (remainingRowWidth > 15.0f)
            {
                ImGui::SameLine(0.0f, cardSpacing);
                ImGui::Dummy(ImVec2(remainingRowWidth, cardHeight));
                if (ImGui::BeginDragDropTarget())
                {
                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                    {
                        std::filesystem::path srcPath(static_cast<const char*>(payload->Data));
                        MoveAssetToDirectory(state, srcPath, state.currentDirectory);
                    }
                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
                    {
                        entt::entity e = *static_cast<const entt::entity*>(payload->Data);
                        SaveEntityAsPrefabInDirectory(state, engine, e, state.currentDirectory);
                    }
                    ImGui::EndDragDropTarget();
                }
            }
        }
    }

    if (isDraggingBox)
    {
        state.selectedPaths = std::move(currentFrameSelected);
        if (!state.selectedPaths.empty())
        {
            state.selectedItemPath = state.selectedPaths.back();
            auto itLead = std::find_if(itemsToShow.begin(), itemsToShow.end(),
                [&](const BrowserItem& bi) { return bi.path == state.selectedItemPath; });
            if (itLead != itemsToShow.end())
            {
                state.selectedIsDir = itLead->isDirectory;
                state.selectedFileSize = itLead->fileSize;
                state.lastSelectedIndex = static_cast<int>(std::distance(itemsToShow.begin(), itLead));
            }
        }
        else
        {
            state.selectedItemPath.clear();
            state.selectedIsDir = false;
            state.selectedFileSize = 0;
            state.lastSelectedIndex = -1;
        }
        SyncMaterialEditorFromSelection(state);
    }

    if (state.deselectOthersOnMouseRelease)
    {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f))
        {
            state.deselectOthersOnMouseRelease = false;
            state.deselectTargetIndex = -1;
        }
        else if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        {
            if (state.deselectTargetIndex >= 0 && state.deselectTargetIndex < static_cast<int>(itemsToShow.size()))
            {
                const auto& tgt = itemsToShow[state.deselectTargetIndex];
                state.selectedPaths.clear();
                state.selectedPaths.push_back(tgt.path);
                state.selectedItemPath = tgt.path;
                state.selectedIsDir = tgt.isDirectory;
                state.selectedFileSize = tgt.fileSize;
                state.lastSelectedIndex = state.deselectTargetIndex;
                SyncMaterialEditorFromSelection(state);
            }
            state.deselectOthersOnMouseRelease = false;
            state.deselectTargetIndex = -1;
        }
    }

    if (isDraggingBox)
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 gridMin = ImGui::GetWindowPos();
        ImVec2 gridMax = ImVec2(gridMin.x + ImGui::GetWindowWidth(), gridMin.y + windowVisibleHeight);
        ImVec2 clampedMin(std::clamp(boxMin.x, gridMin.x, gridMax.x), std::clamp(boxMin.y, gridMin.y, gridMax.y));
        ImVec2 clampedMax(std::clamp(boxMax.x, gridMin.x, gridMax.x), std::clamp(boxMax.y, gridMin.y, gridMax.y));

        if (clampedMax.x > clampedMin.x && clampedMax.y > clampedMin.y)
        {
            dl->AddRectFilled(clampedMin, clampedMax, ImGui::ColorConvertFloat4ToU32(tokens.AccentSubtle));
            dl->AddRect(clampedMin, clampedMax, ImGui::ColorConvertFloat4ToU32(tokens.Accent), 0.0f, 0, 1.5f);
        }
    }

    if (state.isBoxSelecting && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        state.isBoxSelecting = false;

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
        !ImGui::IsAnyItemHovered())
    {
        ClearSelection(state);
        ImGui::OpenPopup("##BrowserBgMenu");
    }
    DrawBackgroundContextMenu(state, engine, state.currentDirectory);

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !ImGui::IsAnyItemHovered())
    {
        state.isBoxSelecting = true;
        state.boxSelectStartPos = ImVec2(io.MousePos.x - childScreenPos.x, io.MousePos.y - childScreenPos.y);
        state.boxSelectStartScroll = ImVec2(ImGui::GetScrollX(), ImGui::GetScrollY());
        state.boxSelectStartWindowPos = ImGui::GetWindowPos();
        state.boxSelectCtrl = io.KeyCtrl;
        state.boxSelectShift = io.KeyShift;
        state.preBoxSelectedPaths = (state.boxSelectCtrl || state.boxSelectShift) ? state.selectedPaths : std::vector<std::filesystem::path>{};
        if (!state.boxSelectCtrl && !state.boxSelectShift)
            ClearSelection(state);
    }

    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
    {
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A) && !state.renamingActive)
        {
            state.selectedPaths.clear();
            for (const auto& itm : itemsToShow)
                state.selectedPaths.push_back(itm.path);

            if (!state.selectedPaths.empty())
            {
                state.selectedItemPath = state.selectedPaths.front();
                state.selectedIsDir = itemsToShow.front().isDirectory;
                state.selectedFileSize = itemsToShow.front().fileSize;
                state.lastSelectedIndex = 0;
                SyncMaterialEditorFromSelection(state);
            }
        }

        if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !state.renamingActive)
        {
            state.isBoxSelecting = false;
            ClearSelection(state);
        }

        if (ImGui::IsKeyPressed(ImGuiKey_F2) && !state.selectedItemPath.empty() && !state.renamingActive)
            BeginRenameForNew(state, state.selectedItemPath);

        const bool enterPressed = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
        if (enterPressed && !state.renamingActive && !state.renameJustCommitted && !io.WantTextInput && !state.selectedItemPath.empty())
        {
            auto it = std::find_if(itemsToShow.begin(), itemsToShow.end(),
                [&](const BrowserItem& bi) { return bi.path == state.selectedItemPath; });
            if (it != itemsToShow.end())
            {
                OpenBrowserItem(state, *it, engine);
            }
            else
            {
                BrowserItem tempItem;
                tempItem.path = state.selectedItemPath;
                tempItem.filename = state.selectedItemPath.filename().string();
                tempItem.stem = state.selectedItemPath.stem().string();
                tempItem.extension = state.selectedItemPath.extension().string();
                std::error_code ec;
                tempItem.isDirectory = std::filesystem::is_directory(state.selectedItemPath, ec);
                OpenBrowserItem(state, tempItem, engine);
            }
        }

        if (ImGui::IsKeyPressed(ImGuiKey_Delete) && !state.selectedPaths.empty() && !state.renamingActive)
            DeleteSelectedPathsWithMeta(state);

        if (!state.renamingActive && !io.WantTextInput)
        {
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C))
                CopySelectedAssetsToClipboard(state, false);

            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_X))
                CopySelectedAssetsToClipboard(state, true);

            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V))
                PasteClipboardAssets(state, state.currentDirectory);

            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D))
                DuplicateSelectedAssets(state);
        }

        if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !state.renamingActive)
            NavigateBack(state);

        if ((ImGui::IsKeyDown(ImGuiKey_LeftAlt) || ImGui::IsKeyDown(ImGuiKey_RightAlt)) && ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
            NavigateBack(state);

        if ((ImGui::IsKeyDown(ImGuiKey_LeftAlt) || ImGui::IsKeyDown(ImGuiKey_RightAlt)) && ImGui::IsKeyPressed(ImGuiKey_RightArrow))
            NavigateForward(state);

        if ((ImGui::IsKeyDown(ImGuiKey_LeftAlt) || ImGui::IsKeyDown(ImGuiKey_RightAlt)) && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
            NavigateUp(state, rootDirectory);
    }

    ImVec2 availSpace = ImGui::GetContentRegionAvail();
    ImGui::Dummy(ImVec2(availSpace.x > 0.0f ? availSpace.x : 1.0f, std::max(availSpace.y, 40.0f)));
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::filesystem::path srcPath(static_cast<const char*>(payload->Data));
            MoveAssetToDirectory(state, srcPath, state.currentDirectory);
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
        {
            entt::entity e = *static_cast<const entt::entity*>(payload->Data);
            SaveEntityAsPrefabInDirectory(state, engine, e, state.currentDirectory);
        }
        ImGui::EndDragDropTarget();
    }

    ImRect gridAreaRect(ImGui::GetWindowPos(), ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), ImGui::GetWindowPos().y + ImGui::GetWindowHeight()));
    if (ImGui::BeginDragDropTargetCustom(gridAreaRect, ImGui::GetID("##FilesGridAreaCustomTarget")))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::filesystem::path srcPath(static_cast<const char*>(payload->Data));
            MoveAssetToDirectory(state, srcPath, state.currentDirectory);
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
        {
            entt::entity e = *static_cast<const entt::entity*>(payload->Data);
            SaveEntityAsPrefabInDirectory(state, engine, e, state.currentDirectory);
        }
        ImGui::EndDragDropTarget();
    }
}

} // namespace rv::AssetBrowserInternal
