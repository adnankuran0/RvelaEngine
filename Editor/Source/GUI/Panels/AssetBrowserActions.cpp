#include "editorpch.h"
#include "Asset/AssetRegistry.h"
#include "Asset/AssetMeta.h"
#include "Scene/Environment.h"
#include "Scene/SceneManager.h"
#include "AssetBrowserState.h"
#include "Scene/Components.h"
#include "Core/Log.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "Asset/Types/PrefabAsset.h"
#include "AssetImporters/MaterialSerializer.h"
#include "AssetImporters/AnimationLibrarySerializer.h"
#include "AssetImporters/TerrainSerializer.h"
#include "AssetImporters/PrefabImporter.h"
#include "Scene/Entity.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Scene/Components/PrefabComponent.h"
#include "Scene/Components/TagComponent.h"
#include "EditorUtils.h"
#include "EditorSelection.h"
#include "Commands/CommandHistory.h"
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif
#include <atomic>
#include "ImportSettingsPanel.h"
#include "MaterialEditorPanel.h"
#include "PrefabEditManager.h"
#include "GUI/AssetImportModal.h"
#include "GUI/EditorModal.h"
#include "GUI/EditorToast.h"
#include "GUI/Style.h"
#include <fstream>
#include <cstdlib>

namespace rv::AssetBrowserInternal {
void DrawReimportWindow(AssetBrowserState& state, AssetImportPipeline& importPipeline)
{
    if (!state.reimportState.open)
        return;

    ImGui::SetNextWindowSize(ImVec2(480, 600), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Asset Import Settings", &state.reimportState.open))
    {
        if (ImportSettingsPanel::DrawAssetSettingsUI(state.reimportState.path, importPipeline, true))
        {
            state.reimportState.open = false;
        }
    }
    ImGui::End();
}

static bool MoveToRecycleBin(const std::filesystem::path& path)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
        return true;

#if defined(_WIN32)
    std::wstring wpath = path.wstring();
    wpath.push_back(L'\0');

    SHFILEOPSTRUCTW fileOp{};
    fileOp.wFunc = FO_DELETE;
    fileOp.pFrom = wpath.c_str();
    fileOp.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    return SHFileOperationW(&fileOp) == 0;
#else
    std::filesystem::remove_all(path, ec);
    return !ec;
#endif
}

class DeleteAssetCommand : public Command
{
public:
    DeleteAssetCommand(AssetBrowserState& state, std::vector<std::filesystem::path> targets)
        : m_State(&state), m_Targets(std::move(targets))
    {
        static std::atomic<uint64_t> s_NextTrashId{ 1 };
        auto cacheDir = AssetManager::Get().GetRegistry().GetCacheDir();
        if (!cacheDir.empty())
            m_BackupRoot = cacheDir / "TrashBackup" / std::to_string(s_NextTrashId.fetch_add(1));
    }

    ~DeleteAssetCommand() override
    {
        if (!m_BackupRoot.empty())
        {
            std::error_code ec;
            std::filesystem::remove_all(m_BackupRoot, ec);
        }
    }

    void Execute() override
    {
        std::error_code ec;
        if (!m_BackupRoot.empty())
            std::filesystem::create_directories(m_BackupRoot, ec);

        m_Entries.clear();
        for (size_t i = 0; i < m_Targets.size(); ++i)
        {
            const auto& orig = m_Targets[i];
            if (!std::filesystem::exists(orig, ec))
                continue;

            BackupEntry entry;
            entry.originalPath = orig;
            entry.isDirectory = std::filesystem::is_directory(orig, ec);

            if (!m_BackupRoot.empty())
            {
                entry.backupPath = m_BackupRoot / ("item_" + std::to_string(i));
                if (entry.isDirectory)
                {
                    std::filesystem::copy(orig, entry.backupPath, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
                }
                else
                {
                    std::filesystem::copy_file(orig, entry.backupPath, std::filesystem::copy_options::overwrite_existing, ec);
                    std::filesystem::path metaOrig(orig.string() + ".rmeta");
                    if (std::filesystem::exists(metaOrig, ec))
                    {
                        entry.originalMetaPath = metaOrig;
                        entry.backupMetaPath = std::filesystem::path(entry.backupPath.string() + ".rmeta");
                        std::filesystem::copy_file(metaOrig, entry.backupMetaPath, std::filesystem::copy_options::overwrite_existing, ec);
                    }
                }
            }

            MoveToRecycleBin(orig);
            if (!entry.originalMetaPath.empty())
                MoveToRecycleBin(entry.originalMetaPath);

            m_Entries.push_back(std::move(entry));
        }

        auto& reg = AssetManager::Get().GetRegistry();
        reg.Scan(reg.GetAssetDir());
        EditorUtils::ClearAssetFileNameCache();

        if (m_State)
        {
            ClearSelection(*m_State);
            m_State->needsRefresh = true;
            m_State->directoryTreeDirty = true;
        }
        AssetBrowserPanel::RequestRefresh();
    }

    void Undo() override
    {
        std::error_code ec;
        for (const auto& entry : m_Entries)
        {
            if (entry.backupPath.empty() || !std::filesystem::exists(entry.backupPath, ec))
                continue;

            if (!entry.originalPath.parent_path().empty())
                std::filesystem::create_directories(entry.originalPath.parent_path(), ec);

            if (entry.isDirectory)
            {
                std::filesystem::copy(entry.backupPath, entry.originalPath, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
            }
            else
            {
                std::filesystem::copy_file(entry.backupPath, entry.originalPath, std::filesystem::copy_options::overwrite_existing, ec);
                if (!entry.backupMetaPath.empty() && std::filesystem::exists(entry.backupMetaPath, ec))
                    std::filesystem::copy_file(entry.backupMetaPath, entry.originalMetaPath, std::filesystem::copy_options::overwrite_existing, ec);
            }
        }

        auto& reg = AssetManager::Get().GetRegistry();
        reg.Scan(reg.GetAssetDir());
        EditorUtils::ClearAssetFileNameCache();

        if (m_State)
        {
            m_State->needsRefresh = true;
            m_State->directoryTreeDirty = true;
        }
        AssetBrowserPanel::RequestRefresh();
        EditorToast::Info("Restored " + std::to_string(m_Entries.size()) + " asset(s)");
    }

    std::string GetName() const override
    {
        return (m_Targets.size() == 1) ? ("Delete " + m_Targets[0].filename().string()) : "Delete Assets";
    }

private:
    struct BackupEntry
    {
        std::filesystem::path originalPath;
        std::filesystem::path originalMetaPath;
        std::filesystem::path backupPath;
        std::filesystem::path backupMetaPath;
        bool isDirectory = false;
    };

    AssetBrowserState* m_State = nullptr;
    std::vector<std::filesystem::path> m_Targets;
    std::filesystem::path m_BackupRoot;
    std::vector<BackupEntry> m_Entries;
};

void DeleteSelectedPathsWithMeta(AssetBrowserState& state)
{
    std::vector<std::filesystem::path> targets = state.selectedPaths;
    if (targets.empty() && !state.selectedItemPath.empty())
        targets.push_back(state.selectedItemPath);

    if (targets.empty())
        return;

    std::string msg = (targets.size() == 1)
        ? ("Move '" + targets[0].filename().string() + "' to Recycle Bin?")
        : ("Move " + std::to_string(targets.size()) + " selected items to Recycle Bin?");

    EditorModal::Confirm("Delete Asset", msg, [&state, targets]() {
        CommandHistory::Get().Execute(std::make_unique<DeleteAssetCommand>(state, targets));
        EditorToast::Info("Moved " + std::to_string(targets.size()) + " item(s) to Recycle Bin");
    }, "Delete", true);
}

void DeletePathWithMeta(AssetBrowserState& state, const std::filesystem::path& path)
{
    if (state.selectedPaths.size() > 1 && IsSelected(state, path))
    {
        DeleteSelectedPathsWithMeta(state);
        return;
    }

    std::string msg = "Move '" + path.filename().string() + "' to Recycle Bin?";
    EditorModal::Confirm("Delete Asset", msg, [&state, path]() {
        CommandHistory::Get().Execute(std::make_unique<DeleteAssetCommand>(state, std::vector<std::filesystem::path>{ path }));
        EditorToast::Info("Moved " + path.filename().string() + " to Recycle Bin");
    }, "Delete", true);
}

static bool MoveSingleAsset(AssetBrowserState& state, const std::filesystem::path& sourcePath, const std::filesystem::path& targetDir)
{
    if (sourcePath.empty() || targetDir.empty())
        return false;

    std::error_code ec;
    if (!std::filesystem::exists(sourcePath, ec) || !std::filesystem::is_directory(targetDir, ec))
        return false;

    if (sourcePath.parent_path() == targetDir)
        return false;

    if (std::filesystem::is_directory(sourcePath, ec))
    {
        if (sourcePath == targetDir)
            return false;

        auto rel = std::filesystem::relative(targetDir, sourcePath, ec);
        if (!ec && !rel.empty() && rel.native()[0] != '.' && rel.string() != "..")
        {
            LOG_WARN("Cannot move folder into its own subfolder: {}", targetDir.string());
            return false;
        }
    }

    auto destPath = targetDir / sourcePath.filename();
    if (std::filesystem::exists(destPath, ec))
    {
        LOG_WARN("Cannot move: an item named '{}' already exists in destination.", destPath.filename().string());
        return false;
    }

    std::filesystem::rename(sourcePath, destPath, ec);
    if (ec)
    {
        ec.clear();
        if (std::filesystem::is_directory(sourcePath, ec))
        {
            std::filesystem::copy(sourcePath, destPath, std::filesystem::copy_options::recursive, ec);
            if (!ec) std::filesystem::remove_all(sourcePath, ec);
        }
        else
        {
            std::filesystem::copy_file(sourcePath, destPath, ec);
            if (!ec) std::filesystem::remove(sourcePath, ec);
        }

        if (ec)
        {
            LOG_ERROR("Move failed for '{}' to '{}': {}", sourcePath.string(), targetDir.string(), ec.message());
            return false;
        }
    }

    auto sourceMeta = std::filesystem::path(sourcePath.string() + ".rmeta");
    auto destMeta = std::filesystem::path(destPath.string() + ".rmeta");
    if (std::filesystem::exists(sourceMeta, ec))
    {
        ec.clear();
        std::filesystem::rename(sourceMeta, destMeta, ec);
        if (ec)
        {
            ec.clear();
            std::filesystem::copy_file(sourceMeta, destMeta, ec);
            if (!ec) std::filesystem::remove(sourceMeta, ec);
        }
    }

    auto it = std::find(state.selectedPaths.begin(), state.selectedPaths.end(), sourcePath);
    if (it != state.selectedPaths.end())
    {
        if (destPath.parent_path() == state.currentDirectory)
            *it = destPath;
        else
            state.selectedPaths.erase(it);
    }

    if (state.selectedItemPath == sourcePath)
    {
        if (destPath.parent_path() == state.currentDirectory)
            state.selectedItemPath = destPath;
        else
            state.selectedItemPath = state.selectedPaths.empty() ? std::filesystem::path() : state.selectedPaths.back();
    }

    return true;
}

bool SaveEntityAsPrefabInDirectory(AssetBrowserState& state, Engine* engine, entt::entity entity, const std::filesystem::path& targetFolder)
{
    if (!engine || entity == entt::null)
        return false;

    Scene& scene = engine->GetActiveScene();
    if (!scene.GetRegistry().valid(entity) || entity == scene.GetRootEntity())
        return false;

    std::vector<entt::entity> entitiesToSave;
    if (EditorSelection::Get().IsSelected(entity) && EditorSelection::Get().GetCount() > 1)
    {
        entitiesToSave = EditorSelection::Get().GetSelectedEntities();
    }
    else
    {
        entitiesToSave.push_back(entity);
    }

    std::error_code ec;
    if (!std::filesystem::exists(targetFolder, ec))
        std::filesystem::create_directories(targetFolder, ec);

    AssetRegistry& reg = AssetManager::Get().GetRegistry();
    std::filesystem::path lastSavedPath;

    for (entt::entity e : entitiesToSave)
    {
        if (!scene.GetRegistry().valid(e) || e == scene.GetRootEntity())
            continue;

        if (scene.HasComponent<TagComponent>(e) && scene.GetComponent<TagComponent>(e).tag == "__PrefabEditorLight__")
            continue;

        std::string entityName = scene.HasComponent<TagComponent>(e)
            ? scene.GetComponent<TagComponent>(e).tag
            : "prefab";
        for (char& c : entityName)
            if (std::string("\\/:*?\"<>|").find(c) != std::string::npos) c = '_';
        if (entityName.empty()) entityName = "prefab";

        std::filesystem::path prefabPath = targetFolder / (entityName + ".rprefab");
        for (int i = 1; std::filesystem::exists(prefabPath); ++i)
            prefabPath = targetFolder / (entityName + std::to_string(i) + ".rprefab");

        AssetMeta meta = reg.GetOrCreateMeta(prefabPath);
        Ref<PrefabAsset> prefab = PrefabImporter::CreatePrefabAsset(prefabPath, meta.uuid, scene, e);
        if (prefab)
        {
            meta.importerID = "PrefabImporter";
            reg.SaveMeta(prefabPath, meta);

            if (!scene.HasComponent<PrefabComponent>(e))
                scene.AddComponent<PrefabComponent>(e, meta.uuid);
            else
                scene.GetComponent<PrefabComponent>(e).SetPrefabID(meta.uuid);

            lastSavedPath = prefabPath;
        }
    }

    if (!lastSavedPath.empty())
    {
        auto assetDir = reg.GetAssetDir();
        if (!assetDir.empty() && std::filesystem::exists(assetDir))
            reg.Scan(assetDir);

        scene.SetDirty(true);
        state.needsRefresh = true;
        state.directoryTreeDirty = true;
        AssetBrowserPanel::RequestRename(lastSavedPath);
        return true;
    }

    return false;
}

bool MoveAssetToDirectory(AssetBrowserState& state, const std::filesystem::path& sourcePath, const std::filesystem::path& targetDir)
{
    bool anyMoved = false;

    if (state.selectedPaths.size() > 1 && IsSelected(state, sourcePath))
    {
        auto pathsToMove = state.selectedPaths;
        for (const auto& p : pathsToMove)
        {
            if (MoveSingleAsset(state, p, targetDir))
                anyMoved = true;
        }
    }
    else
    {
        anyMoved = MoveSingleAsset(state, sourcePath, targetDir);
    }

    if (anyMoved)
    {
        auto& reg = AssetManager::Get().GetRegistry();
        reg.Scan(reg.GetAssetDir());
        EditorUtils::ClearAssetFileNameCache();

        state.needsRefresh = true;
        state.directoryTreeDirty = true;
    }

    return anyMoved;
}

static std::vector<std::filesystem::path> CollectActionableSelectedPaths(const AssetBrowserState& state)
{
    std::vector<std::filesystem::path> paths = state.selectedPaths;
    if (paths.empty() && !state.selectedItemPath.empty())
        paths.push_back(state.selectedItemPath);

    paths.erase(
        std::remove_if(paths.begin(), paths.end(), [](const std::filesystem::path& p) {
            return p.empty() || p.string().find('#') != std::string::npos;
        }),
        paths.end());

    return paths;
}

static void FinalizeAssetBrowserMutation(
    AssetBrowserState& state,
    const std::vector<std::filesystem::path>& newSelection,
    bool createMetaForFiles)
{
    auto& reg = AssetManager::Get().GetRegistry();
    std::error_code ec;

    if (createMetaForFiles)
    {
        for (const auto& p : newSelection)
        {
            if (!std::filesystem::is_directory(p, ec))
                reg.GetOrCreateMeta(p);
        }
    }

    reg.Scan(reg.GetAssetDir());
    EditorUtils::ClearAssetFileNameCache();

    if (!newSelection.empty())
    {
        state.selectedPaths = newSelection;
        state.selectedItemPath = newSelection.back();
        state.selectedIsDir = std::filesystem::is_directory(state.selectedItemPath, ec);
        state.selectedFileSize = state.selectedIsDir ? 0 : std::filesystem::file_size(state.selectedItemPath, ec);
    }

    state.needsRefresh = true;
    state.directoryTreeDirty = true;
}

static bool CopyAssetToDirectory(
    const std::filesystem::path& sourcePath,
    const std::filesystem::path& targetDir,
    std::filesystem::path& outDestPath)
{
    if (sourcePath.empty() || targetDir.empty())
        return false;

    if (sourcePath.string().find('#') != std::string::npos)
        return false;

    std::error_code ec;
    if (!std::filesystem::exists(sourcePath, ec) || !std::filesystem::is_directory(targetDir, ec))
        return false;

    if (std::filesystem::is_directory(sourcePath, ec))
    {
        if (ArePathsEqual(targetDir, sourcePath) || IsSubpathOf(targetDir, sourcePath))
        {
            LOG_WARN("Cannot copy folder into itself or its own subfolder: {}", targetDir.string());
            return false;
        }

        std::filesystem::path destPath = MakeUniquePath(targetDir, sourcePath.filename().string(), "");
        if (!std::filesystem::create_directories(destPath, ec) && ec)
        {
            LOG_ERROR("Copy folder failed for '{}' to '{}': {}", sourcePath.string(), destPath.string(), ec.message());
            return false;
        }

        for (auto it = std::filesystem::recursive_directory_iterator(sourcePath, ec);
             !ec && it != std::filesystem::recursive_directory_iterator();
             it.increment(ec))
        {
            const bool entryIsDir = it->is_directory(ec);
            const auto& entryPath = it->path();

            if (IsEditorSupportEntry(entryPath, entryIsDir))
            {
                if (entryIsDir)
                    it.disable_recursion_pending();
                continue;
            }

            if (!entryIsDir && entryPath.extension() == ".rmeta")
                continue;

            auto rel = std::filesystem::relative(entryPath, sourcePath, ec);
            if (ec || rel.empty())
                continue;

            std::filesystem::path targetEntry = destPath / rel;
            if (entryIsDir)
            {
                std::filesystem::create_directories(targetEntry, ec);
            }
            else
            {
                if (!targetEntry.parent_path().empty())
                    std::filesystem::create_directories(targetEntry.parent_path(), ec);
                std::filesystem::copy_file(entryPath, targetEntry, std::filesystem::copy_options::overwrite_existing, ec);
            }

            if (ec)
            {
                LOG_ERROR("Copy failed for '{}' to '{}': {}", entryPath.string(), targetEntry.string(), ec.message());
                return false;
            }
        }

        if (ec)
        {
            LOG_ERROR("Copy failed while iterating '{}': {}", sourcePath.string(), ec.message());
            return false;
        }

        outDestPath = destPath;
        return true;
    }

    std::filesystem::path destPath = MakeUniquePath(targetDir, sourcePath.stem().string(), sourcePath.extension().string());
    std::filesystem::copy_file(sourcePath, destPath, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec)
    {
        LOG_ERROR("Copy failed for '{}' to '{}': {}", sourcePath.string(), destPath.string(), ec.message());
        return false;
    }

    outDestPath = destPath;
    return true;
}

void CopySelectedAssetsToClipboard(AssetBrowserState& state, bool isCut)
{
    auto paths = CollectActionableSelectedPaths(state);
    if (paths.empty())
        return;

    state.clipboardPaths = std::move(paths);
    state.clipboardIsCut = isCut;

    if (state.clipboardPaths.size() == 1)
    {
        EditorToast::Info(std::string(isCut ? "Cut " : "Copied ") + state.clipboardPaths[0].filename().string());
    }
    else
    {
        EditorToast::Info(std::string(isCut ? "Cut " : "Copied ") + std::to_string(state.clipboardPaths.size()) + " items");
    }
}

void PasteClipboardAssets(AssetBrowserState& state, const std::filesystem::path& targetDir)
{
    if (state.clipboardPaths.empty() || targetDir.empty() || IsModelFile(targetDir))
        return;

    if (state.clipboardIsCut)
    {
        bool anyMoved = false;
        for (const auto& p : state.clipboardPaths)
        {
            if (MoveSingleAsset(state, p, targetDir))
                anyMoved = true;
        }

        if (anyMoved)
        {
            size_t count = state.clipboardPaths.size();
            FinalizeAssetBrowserMutation(state, {}, false);
            state.clipboardPaths.clear();
            state.clipboardIsCut = false;
            EditorToast::Info("Moved " + std::to_string(count) + " item(s)");
        }
        return;
    }

    std::vector<std::filesystem::path> pastedPaths;
    pastedPaths.reserve(state.clipboardPaths.size());
    for (const auto& p : state.clipboardPaths)
    {
        std::filesystem::path destPath;
        if (CopyAssetToDirectory(p, targetDir, destPath))
            pastedPaths.push_back(std::move(destPath));
    }

    if (!pastedPaths.empty())
    {
        FinalizeAssetBrowserMutation(state, pastedPaths, true);
        if (pastedPaths.size() == 1)
            EditorToast::Info("Pasted " + pastedPaths[0].filename().string());
        else
            EditorToast::Info("Pasted " + std::to_string(pastedPaths.size()) + " items");
    }
}

void DuplicateSelectedAssets(AssetBrowserState& state)
{
    auto paths = CollectActionableSelectedPaths(state);
    if (paths.empty())
        return;

    std::vector<std::filesystem::path> duplicatedPaths;
    duplicatedPaths.reserve(paths.size());
    for (const auto& p : paths)
    {
        std::filesystem::path parentDir = p.parent_path();
        if (parentDir.empty())
            continue;

        std::filesystem::path destPath;
        if (CopyAssetToDirectory(p, parentDir, destPath))
            duplicatedPaths.push_back(std::move(destPath));
    }

    if (!duplicatedPaths.empty())
    {
        FinalizeAssetBrowserMutation(state, duplicatedPaths, true);
        if (duplicatedPaths.size() == 1)
            EditorToast::Info("Duplicated " + duplicatedPaths[0].filename().string());
        else
            EditorToast::Info("Duplicated " + std::to_string(duplicatedPaths.size()) + " items");
    }
}

static void HandleReimport(AssetBrowserState& state, const std::filesystem::path& path, AssetImportPipeline& importPipeline)
{
    state.reimportState.open = true;
    state.reimportState.path = path;
    ImportSettingsPanel::SetInspectedAsset(path);
}

static void CreateEmptyTextFile(const std::filesystem::path& path, const std::string& content = "")
{
    std::ofstream f(path);
    if (!f) { LOG_ERROR("Could not create file: {}", path.string()); return; }
    f << content;
}

static std::string MakeLuaTemplate(const std::string& scriptType)
{
    return
        "---@class " + scriptType + " : ScriptInstance\n" +
        "local " + scriptType + " = {}\n\n" +
        "function " + scriptType + ":OnReady()\n" +
        "end\n\n" +
        "function " + scriptType + ":OnUpdate(dt)\n" +
        "end\n\n" +
        "return " + scriptType + "\n";
}

static std::string MakeShaderTemplate()
{
    return
        "shader_type spatial;\n"
        "render_mode lit;\n\n"
        "uniform vec4 u_Color : source_color = vec4(1.0, 1.0, 1.0, 1.0);\n"
        "uniform float u_Metallic : hint_range(0.0, 1.0) = 0.0;\n"
        "uniform float u_Roughness : hint_range(0.0, 1.0) = 0.5;\n"
        "uniform sampler2D u_MainTexture;\n\n"
        "void vertex() {\n"
        "    // Modify VERTEX, NORMAL, UV, etc.\n"
        "}\n\n"
        "void fragment() {\n"
        "    vec4 tex = texture(u_MainTexture, UV);\n"
        "    ALBEDO = tex.rgb * u_Color.rgb;\n"
        "    ALPHA = tex.a * u_Color.a;\n"
        "    METALLIC = u_Metallic;\n"
        "    ROUGHNESS = u_Roughness;\n"
        "}\n";
}

std::filesystem::path MakeUniquePath(const std::filesystem::path& dir,
    const std::string& stem, const std::string& ext)
{
    auto p = dir / (stem + ext);
    int i = 1;
    while (std::filesystem::exists(p))
        p = dir / (stem + std::to_string(i++) + ext);
    return p;
}

void BeginRenameForNew(AssetBrowserState& state, const std::filesystem::path& path)
{
    const bool isDir = std::filesystem::is_directory(path);
    state.renamingPath = path;
    state.renamingActive = true;
    state.renameExtension = isDir ? "" : path.extension().string();
    const std::string initial = isDir ? path.filename().string() : path.stem().string();
    strncpy_s(state.renameBuffer, sizeof(state.renameBuffer), initial.c_str(), _TRUNCATE);
    state.searchBuffer[0] = '\0';
    SetSingleSelection(state, path);
    state.needsRefresh = true;
    state.directoryTreeDirty = true;
}

void RenamePathWithMeta(AssetBrowserState& state, const std::filesystem::path& oldPath, const std::string& newName)
{
    if (newName.empty())
    {
        SetSingleSelection(state, oldPath);
        return;
    }

    auto newPath = oldPath.parent_path() / newName;
    if (newPath == oldPath)
    {
        SetSingleSelection(state, newPath);
        return;
    }

    if (std::filesystem::exists(newPath))
    {
        LOG_WARN("Rename skipped, already exists: {}", newName);
        SetSingleSelection(state, oldPath);
        return;
    }

    std::error_code ec;
    std::filesystem::rename(oldPath, newPath, ec);
    if (ec)
    {
        LOG_ERROR("Rename failed: {}", ec.message());
        SetSingleSelection(state, oldPath);
        return;
    }

    auto oldMeta = std::filesystem::path(oldPath.string() + ".rmeta");
    auto newMeta = std::filesystem::path(newPath.string() + ".rmeta");
    auto& reg = AssetManager::Get().GetRegistry();

    if (std::filesystem::exists(oldMeta))
    {
        std::filesystem::rename(oldMeta, newMeta, ec);
        if (ec) LOG_WARN("Meta rename failed: {}", ec.message());
    }
    else if (!std::filesystem::is_directory(newPath))
    {
        reg.GetOrCreateMeta(newPath);
    }

    if (newPath.extension() == ".lua")
    {
        std::string content;
        {
            std::ifstream in(newPath);
            std::stringstream ss;
            ss << in.rdbuf();
            content = ss.str();
        }
        if (content == MakeLuaTemplate(oldPath.stem().string()))
            CreateEmptyTextFile(newPath, MakeLuaTemplate(newPath.stem().string()));
    }

    AssetUUID assetUuid = EditorUtils::ReadUUIDFromMeta(newPath.string());
    if (assetUuid.IsValid())
    {
        reg.RegisterPath(assetUuid, newPath);
    }

    reg.Scan(reg.GetAssetDir());
    EditorUtils::ClearAssetFileNameCache();

    SetSingleSelection(state, newPath);

    state.needsRefresh = true;
    state.directoryTreeDirty = true;
}


static void OpenInVSCode(const std::filesystem::path& targetPath)
{
    std::filesystem::path scriptsDir = ProjectManager::GetAssetDirectory() / "Scripts";
    std::string cmd;
    if (std::filesystem::is_directory(targetPath))
    {
        cmd = "code \"" + targetPath.string() + "\"";
    }
    else if (targetPath.extension() == ".lua" && std::filesystem::exists(scriptsDir))
    {
        cmd = "code \"" + scriptsDir.string() + "\" \"" + targetPath.string() + "\"";
    }
    else
    {
        cmd = "code \"" + targetPath.string() + "\"";
    }
    std::system(cmd.c_str());
}

void OpenBrowserItem(AssetBrowserState& state, const BrowserItem& item, Engine* engine)
{
    if (item.isDirectory)
    {
        NavigateTo(state, item.path);
    }
    else if (IsModelFile(item.path) && item.subAssetCount > 0)
    {
        NavigateTo(state, item.path);
    }
    else if (item.isSubAsset && (item.extension == ".Mesh" || item.extension == ".SkeletalMesh"))
    {
        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(item.path.string());
        if (uuid.IsValid() && engine)
        {
            glm::vec3 spawnPos(0.0f);
            if (auto* cam = engine->GetCameraOverride())
                spawnPos = cam->Position + cam->Front * 5.0f;
            Entity e = engine->GetActiveScene().CreateEntity(item.stem);
            e.GetComponent<TransformComponent>().SetPosition(spawnPos);
            if (item.extension == ".Mesh")
            {
                e.AddComponent<MeshComponent>().SetMesh(uuid);
                e.AddComponent<MeshRendererComponent>();
            }
            else
            {
                e.AddComponent<SkeletalMeshComponent>().SetMesh(uuid);
                e.AddComponent<SkeletalMeshRendererComponent>();
            }
            EditorSelection::Get().Select(e.GetHandle());
        }
    }
    else if (item.extension == ".rscene")
    {
        if (engine)
        {
            CommandHistory::Get().Clear();
            EditorSelection::Get().Clear();
            engine->GetSceneManager().LoadScene(item.path.string());
        }
    }
    else if (item.extension == ".rprefab")
    {
        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(item.path.string());
        if (uuid.IsValid() && engine)
        {
            glm::vec3 spawnPos(0.0f);
            if (auto* cam = engine->GetCameraOverride())
                spawnPos = cam->Position + cam->Front * 5.0f;
            Entity inst = engine->GetActiveScene().Instantiate(uuid, spawnPos);
            if (inst.GetHandle() != entt::null)
                EditorSelection::Get().Select(inst.GetHandle());
        }
    }
    else if (item.extension == ".rmat")
    {
        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(item.path.string());
        if (uuid.IsValid())
        {
            MaterialEditorPanel::OpenMaterial(uuid);
        }
    }
    else if (item.extension == ".rterrain")
    {
        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(item.path.string());
        if (uuid.IsValid() && engine)
        {
            Entity e = engine->GetActiveScene().CreateEntity(item.stem);
            e.AddComponent<TerrainComponent>().SetTerrainAsset(uuid);
            e.AddComponent<TerrainColliderComponent>();
            EditorSelection::Get().Select(e.GetHandle());
            engine->GetActiveScene().SetDirty(true);
        }
    }
    else if (item.extension == ".glsl" || item.extension == ".lua" || item.extension == ".rshader")
    {
        if (item.extension == ".lua")
            OpenInVSCode(item.path);
        else
        {
            std::string command = "code \"" + item.path.string() + "\"";
            std::system(command.c_str());
        }
    }
    else if (item.extension == ".png" || item.extension == ".jpeg" ||
             item.extension == ".jpg" || item.extension == ".tga")
    {
        std::string command = "\"" + item.path.string() + "\"";
        std::system(command.c_str());
    }
}

void DrawBackgroundContextMenu(AssetBrowserState& state, Engine* engine, const std::filesystem::path& currentDir)
{
    if (ImGui::BeginPopup("##BrowserBgMenu"))
    {
        if (ImGui::BeginMenu("New"))
        {
            if (ImGui::MenuItem("Folder"))
            {
                auto newPath = MakeUniquePath(currentDir, "New Folder", "");
                std::error_code ec;
                std::filesystem::create_directory(newPath, ec);
                if (!ec) BeginRenameForNew(state, newPath);
                else LOG_ERROR("Create folder failed: {}", ec.message());
            }

            ImGui::Separator();

            auto& assetReg = AssetManager::Get().GetRegistry();

            if (ImGui::MenuItem("Material"))
            {
                auto newPath = MakeUniquePath(currentDir, "NewMaterial", ".rmat");
                MaterialSerializer::CreateNew(newPath, assetReg);
                assetReg.Scan(assetReg.GetAssetDir());
                BeginRenameForNew(state, newPath);
            }

            if (ImGui::MenuItem("Terrain"))
            {
                auto newPath = MakeUniquePath(currentDir, "NewTerrain", ".rterrain");
                TerrainSerializer::CreateNew(newPath, assetReg);
                assetReg.Scan(assetReg.GetAssetDir());
                EditorUtils::ClearAssetFileNameCache();
                BeginRenameForNew(state, newPath);
            }

            if (ImGui::MenuItem("AnimationLibrary"))
            {
                auto newPath = MakeUniquePath(currentDir, "NewAnimationLibrary", ".ranimlib");
                AnimationLibrarySerializer::CreateNew(newPath, assetReg);
                assetReg.Scan(assetReg.GetAssetDir());
                BeginRenameForNew(state, newPath);
            }

            if (ImGui::MenuItem("Scene"))
            {
                auto newPath = MakeUniquePath(currentDir, "NewScene", ".rscene");
                auto scene = engine->GetSceneManager().CreateScene("NewScene");
                Path defaultHdr = ENGINE_PATH("Textures/skybox/environment.hdr");
                if (defaultHdr.Exists())
                {
                    scene->GetEnvironment().GetSkybox().InitHDR(defaultHdr);
                }
                engine->GetSceneManager().SaveScene(*scene, newPath.string());
                assetReg.GetOrCreateMeta(newPath);
                assetReg.Scan(assetReg.GetAssetDir());
                BeginRenameForNew(state, newPath);
            }

            if (ImGui::MenuItem("Lua Script"))
            {
                auto newPath = MakeUniquePath(currentDir, "NewScript", ".lua");
                CreateEmptyTextFile(newPath, MakeLuaTemplate(newPath.stem().string()));
                assetReg.GetOrCreateMeta(newPath);
                assetReg.Scan(assetReg.GetAssetDir());
                BeginRenameForNew(state, newPath);
            }

            if (ImGui::MenuItem("Shader"))
            {
                auto newPath = MakeUniquePath(currentDir, "NewShader", ".rshader");
                CreateEmptyTextFile(newPath, MakeShaderTemplate());
                assetReg.GetOrCreateMeta(newPath);
                assetReg.Scan(assetReg.GetAssetDir());
                BeginRenameForNew(state, newPath);
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        const bool canPaste = !state.clipboardPaths.empty() && !IsModelFile(currentDir);
        if (!canPaste) ImGui::BeginDisabled();
        if (ImGui::MenuItem("Paste", "Ctrl+V"))
            PasteClipboardAssets(state, currentDir);
        if (!canPaste) ImGui::EndDisabled();

        ImGui::Separator();

        if (ImGui::MenuItem("Refresh"))
        {
            auto& reg = AssetManager::Get().GetRegistry();
            reg.Scan(reg.GetAssetDir());
            EditorUtils::ClearAssetFileNameCache();
            state.needsRefresh = true;
            state.directoryTreeDirty = true;
        }

        if (ImGui::MenuItem("Open in Explorer"))
        {
            std::string cmd = "explorer \"" + currentDir.string() + "\"";
            std::system(cmd.c_str());
        }

        if (ImGui::MenuItem("Open in VS Code"))
        {
            OpenInVSCode(currentDir);
        }

        ImGui::EndPopup();
    }
}

void DrawItemContextMenu(AssetBrowserState& state, const std::filesystem::path& itemPath, AssetImportPipeline& importPipeline)
{
    std::string popupId = "##ItemMenu_" + itemPath.filename().string();

    if (ImGui::BeginPopup(popupId.c_str()))
    {
        if (state.selectedPaths.size() > 1)
        {
            ImGui::TextDisabled("%d items selected", (int)state.selectedPaths.size());
        }
        else
        {
            ImGui::TextDisabled("%s", itemPath.filename().string().c_str());
        }
        ImGui::Separator();

        if (state.selectedPaths.size() <= 1)
        {
            if (itemPath.extension() == ".rprefab")
            {
                if (ImGui::MenuItem("Edit Prefab"))
                {
                    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(itemPath.string());
                    if (uuid.IsValid() && Engine::Get())
                        PrefabEditManager::Get().OpenPrefab(*Engine::Get(), uuid);
                }
                if (ImGui::MenuItem("Open in Prefab Mode"))
                {
                    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(itemPath.string());
                    if (uuid.IsValid() && Engine::Get())
                        PrefabEditManager::Get().OpenPrefab(*Engine::Get(), uuid);
                }
                if (ImGui::MenuItem("Instantiate in Scene"))
                {
                    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(itemPath.string());
                    if (uuid.IsValid() && Engine::Get())
                    {
                        glm::vec3 spawnPos(0.0f);
                        if (auto* cam = Engine::Get()->GetCameraOverride())
                            spawnPos = cam->Position + cam->Front * 5.0f;
                        Entity inst = Engine::Get()->GetActiveScene().Instantiate(uuid, spawnPos);
                        if (inst.GetHandle() != entt::null)
                            EditorSelection::Get().Select(inst.GetHandle());
                    }
                }
                ImGui::Separator();
            }

            if (itemPath.extension() == ".rmat")
            {
                if (ImGui::MenuItem("Edit in Material Editor"))
                {
                    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(itemPath.string());
                    if (uuid.IsValid())
                        MaterialEditorPanel::OpenMaterial(uuid);
                }
                ImGui::Separator();
            }

            if (ImGui::MenuItem("Rename", "F2"))
            {
                BeginRenameForNew(state, itemPath);
            }
        }

        const bool isSubAsset = (itemPath.string().find('#') != std::string::npos);
        if (!isSubAsset)
        {
            if (ImGui::MenuItem("Copy", "Ctrl+C"))
                CopySelectedAssetsToClipboard(state, false);

            if (ImGui::MenuItem("Cut", "Ctrl+X"))
                CopySelectedAssetsToClipboard(state, true);

            if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
                DuplicateSelectedAssets(state);

            if (state.selectedPaths.size() <= 1 && std::filesystem::is_directory(itemPath) && !state.clipboardPaths.empty())
            {
                if (ImGui::MenuItem("Paste Into"))
                    PasteClipboardAssets(state, itemPath);
            }
        }

        if (ImGui::MenuItem("Delete", "Del"))
        {
            DeletePathWithMeta(state, itemPath);
        }

        ImGui::Separator();

        if (state.selectedPaths.size() <= 1)
        {
            if (ImGui::MenuItem("Copy Path"))
                ImGui::SetClipboardText(itemPath.string().c_str());

            if (ImGui::MenuItem("Copy Relative Path"))
            {
                std::error_code ec;
                auto rel = std::filesystem::relative(itemPath, ProjectManager::GetAssetDirectory(), ec);
                if (!ec) ImGui::SetClipboardText(rel.string().c_str());
            }
        }
        else
        {
            if (ImGui::MenuItem("Copy Paths"))
            {
                std::string allPaths;
                for (size_t i = 0; i < state.selectedPaths.size(); ++i)
                {
                    if (i > 0) allPaths += "\n";
                    allPaths += state.selectedPaths[i].string();
                }
                ImGui::SetClipboardText(allPaths.c_str());
            }

            if (ImGui::MenuItem("Copy Relative Paths"))
            {
                std::string allRel;
                std::error_code ec;
                for (size_t i = 0; i < state.selectedPaths.size(); ++i)
                {
                    if (i > 0) allRel += "\n";
                    auto rel = std::filesystem::relative(state.selectedPaths[i], ProjectManager::GetAssetDirectory(), ec);
                    if (!ec) allRel += rel.string();
                    else allRel += state.selectedPaths[i].string();
                }
                ImGui::SetClipboardText(allRel.c_str());
            }
        }

        ImGui::Separator();

        if (state.selectedPaths.size() <= 1)
        {
            if (ImGui::MenuItem("Open in Explorer"))
            {
                auto dir = std::filesystem::is_directory(itemPath)
                    ? itemPath
                    : itemPath.parent_path();
                std::string cmd = "explorer \"" + dir.string() + "\"";
                std::system(cmd.c_str());
            }

            if (std::filesystem::is_directory(itemPath))
            {
                if (ImGui::MenuItem("Open in VS Code"))
                {
                    OpenInVSCode(itemPath);
                }
            }
            else
            {
                auto ext = itemPath.extension();
                if (ext == ".glsl" || ext == ".lua")
                {
                    if (ImGui::MenuItem("Open in VS Code"))
                    {
                        OpenInVSCode(itemPath);
                    }
                }

                if (ImGui::MenuItem("Import Settings..."))
                    HandleReimport(state, itemPath, importPipeline);

                if (ImGui::MenuItem("Reimport"))
                    AssetImportModal::StartImportFiles(importPipeline, { itemPath }, true);
            }
        }
        else
        {
            if (ImGui::MenuItem("Open in Explorer"))
            {
                auto dir = std::filesystem::is_directory(itemPath)
                    ? itemPath
                    : itemPath.parent_path();
                std::string cmd = "explorer \"" + dir.string() + "\"";
                std::system(cmd.c_str());
            }

            bool anyReimportable = false;
            for (const auto& p : state.selectedPaths)
            {
                if (!std::filesystem::is_directory(p))
                {
                    auto metaP = std::filesystem::path(p.string() + ".rmeta");
                    if (std::filesystem::exists(metaP))
                    {
                        anyReimportable = true;
                        break;
                    }
                }
            }

            if (anyReimportable && ImGui::MenuItem("Reimport All"))
            {
                for (const auto& p : state.selectedPaths)
                {
                    if (!std::filesystem::is_directory(p))
                        HandleReimport(state, p, importPipeline);
                }
            }
        }

        ImGui::EndPopup();
    }
}

} // namespace rv::AssetBrowserInternal




