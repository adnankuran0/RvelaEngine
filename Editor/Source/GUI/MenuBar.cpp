#include "editorpch.h"
#include "GLFW/glfw3.h"
#include "Core/Window.h"
#include "MenuBar.h"
#include "Build/StandaloneExporter.h"
#include "EditorActions.h"
#include "Core/Engine.h"
#include "Asset/AssetImportPipeline.h"
#include "Asset/AssetRegistry.h"
#include "AssetImporters/MaterialSerializer.h"
#include <imgui.h>
#include "Dialogs.h"
#include "EditorFileDialog.h"
#include "AssetImportModal.h"
#include "EditorModal.h"
#include "EditorToast.h"
#include "EditorUtils.h"
#include "tinyfiledialogs.h"
#include "Asset/AssetManager.h"
#include "Core/ProjectManager.h"
#include "Panels/ProjectSettingsPanel.h"
#include "Panels/ProjectSelectorPanel.h"
#include "EditorSettings.h"
#include "Commands/CommandHistory.h"
#include "Renderer/RenderLayer.h"
#include "Panels/EditorPanel.h"
#include "Panels/ImportSettingsPanel.h"
#include "Panels/MaterialEditorPanel.h"
#include "Viewport.h"
#include "Panels/SceneHierarchyPanel.h"
#include "Panels/InspectorPanel.h"
#include "Panels/EnvironmentPanel.h"
#include "Panels/AssetBrowserPanel.h"
#include "Panels/MixerPanel.h"
#include "Panels/AnimatorPanel.h"
#include "Panels/ConsolePanel.h"
#include "PrefabEditManager.h"
#include "Style.h"

using namespace rv;

void MenuBar::Draw(Engine* engine, AssetImportPipeline& assetImporter, const EditorPanels& panels)
{
    auto& registry = AssetManager::Get().GetRegistry();

    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            if (PrefabEditManager::Get().IsInPrefabMode())
            {
                if (ImGui::MenuItem("Save Prefab", "Ctrl+S"))
                {
                    PrefabEditManager::Get().SaveCurrentPrefab(*engine);
                    EditorToast::Success("Prefab saved");
                }

                if (ImGui::MenuItem("Return to Scene", "Esc"))
                {
                    EditorModal::ConfirmSaveDiscardCancel(
                        "Exit Prefab Mode",
                        "Save changes to the prefab before returning to the scene?",
                        [engine]() { return PrefabEditManager::Get().SaveCurrentPrefab(*engine); },
                        [engine]() { PrefabEditManager::Get().ExitPrefabMode(*engine, false); });
                }

                ImGui::Separator();
            }
            else
            {
                if (ImGui::MenuItem("New scene", "Ctrl+N"))
                    EditorActions::NewScene(*engine);

                if (ImGui::MenuItem("Open scene", "Ctrl+O"))
                    EditorActions::OpenScene(*engine);

                if (ImGui::MenuItem("Save scene", "Ctrl+S"))
                    EditorActions::SaveScene(*engine);

                if (ImGui::MenuItem("Save scene as", "Ctrl+Shift+S"))
                    EditorActions::SaveSceneAs(*engine);

                ImGui::Separator();
            }

            if (ImGui::MenuItem("Switch Project"))
            {
                EditorModal::ConfirmUnsavedScene(*engine, [selector = panels.projectSelector]() {
                    if (selector)
                        selector->Open();
                }, "switching projects");
            }

            if (ImGui::MenuItem("Open VS Code Workspace", nullptr, false, ProjectManager::IsProjectLoaded()))
                EditorUtils::OpenVSCodeWorkspace();

            if (ImGui::MenuItem("Save Project"))
            {
                ProjectManager::SaveActiveProject();
            }

            if (ImGui::MenuItem("Run in Runtime", "Ctrl+F5", false, ProjectManager::IsProjectLoaded()))
            {
                std::string err;
                if (!EditorUtils::LaunchActiveProject(*engine, &err))
                {
                    LOG_ERROR("Failed to launch runtime: {}", err);
                }
            }

            if (ImGui::MenuItem("Export project", nullptr, false, ProjectManager::IsProjectLoaded() && !StandaloneExporter::IsExporting()))
            {
                auto activeProj = ProjectManager::GetActiveProject();
                if (activeProj)
                {
                    std::string chosen = Dialogs::SelectFolderDialog("Select Export Directory");
                    if (!chosen.empty())
                    {
                        StandaloneExporter::StartExport(
                            chosen,
                            activeProj->projectFolderPath,
                            activeProj->name,
                            activeProj->GetSettings().iconPath);
                    }
                }
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Import assets"))
            {
                const char* filterPatterns[] = {
                    "*.png", "*.jpeg", "*.jpg", "*.tga",
                    "*.fbx", "*.gltf", "*.obj", "*.glb"
                };
                std::string defaultPath = ProjectManager::IsProjectLoaded()
                    ? ProjectManager::GetProjectPath().string()
                    : "";
                const char* selected = tinyfd_openFileDialog(
                    "Select assets to import", defaultPath.c_str(), 8, filterPatterns, NULL, 1);

                if (selected)
                {
                    std::vector<std::filesystem::path> filesToImport;
                    std::string pathsStr(selected);
                    size_t start = 0;
                    size_t end = pathsStr.find('|');

                    while (end != std::string::npos)
                    {
                        std::string item = pathsStr.substr(start, end - start);
                        if (!item.empty())
                            filesToImport.emplace_back(item);
                        start = end + 1;
                        end = pathsStr.find('|', start);
                    }

                    std::string lastFile = pathsStr.substr(start);
                    if (!lastFile.empty())
                        filesToImport.emplace_back(lastFile);

                    if (!filesToImport.empty())
                        AssetImportModal::StartImportFiles(assetImporter, std::move(filesToImport));
                }
            }

            if (ImGui::MenuItem("Reimport all assets"))
            {
                EditorModal::Confirm(
                    "Reimport All Assets",
                    "Reimport all assets in the project? This may take a moment.",
                    [&assetImporter]() {
                        AssetImportModal::StartReimportAll(assetImporter);
                    },
                    "Reimport");
            }

            if (ImGui::MenuItem("Create Material"))
            {
                std::filesystem::path initialDir = ProjectManager::GetAssetDirectory();
                if (std::filesystem::exists(initialDir / "Materials"))
                    initialDir /= "Materials";

                EditorFileDialog::Open(
                    "Create Material",
                    FileDialogMode::SaveFile,
                    { ".rmat" },
                    initialDir,
                    [&registry](const std::filesystem::path& chosen) {
                        MaterialSerializer::CreateNew(chosen, registry);
                        registry.Scan(registry.GetAssetDir());
                    },
                    "NewMaterial.rmat"
                );
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Quit"))
            {
                EditorModal::ConfirmUnsavedScene(*engine, [engine]() {
                    glfwSetWindowShouldClose(engine->GetWindow().GetGLFWWindow(), true);
                }, "quitting");
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit"))
        {
            const bool isEditMode = (engine && engine->GetActiveScene().GetState() == SceneState::EDIT);

            std::string undoLabel = "Undo";
            if (CommandHistory::Get().CanUndo())
                undoLabel += " " + CommandHistory::Get().GetUndoName();
            if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, isEditMode && CommandHistory::Get().CanUndo()))
            {
                if (isEditMode)
                    CommandHistory::Get().Undo();
            }

            std::string redoLabel = "Redo";
            if (CommandHistory::Get().CanRedo())
                redoLabel += " " + CommandHistory::Get().GetRedoName();
            if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, isEditMode && CommandHistory::Get().CanRedo()))
            {
                if (isEditMode)
                    CommandHistory::Get().Redo();
            }

            ImGui::Separator();


            if (ImGui::MenuItem("Project Settings..."))
            {
                if (panels.projectSettings)
                    panels.projectSettings->Open();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View"))
        {
            const bool hasTransformSelection = EditorUtils::HasTransformSelection(*engine);
            if (ImGui::MenuItem("Align Transform with View", "Ctrl+Alt+M", false, hasTransformSelection))
            {
                EditorUtils::AlignSelectedWithView(*engine);
            }
            if (ImGui::MenuItem("Snap to Floor", "PageDown", false, hasTransformSelection))
            {
                EditorUtils::SnapSelectedToFloor(*engine, false);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Maximize Viewport", "Shift+Space", panels.isViewportMaximized))
            {
                if (panels.onToggleMaximizeViewport)
                    panels.onToggleMaximizeViewport();
            }

            if (ImGui::MenuItem("Reset Layout"))
            {
                EditorModal::Confirm(
                    "Reset Layout",
                    "Reset all editor panels to their default layout?",
                    [cb = panels.onResetLayout]() {
                        if (cb) cb();
                    },
                    "Reset");
            }

            ImGui::Separator();

            for (EditorPanel* panel : panels.viewPanels)
            {
                if (!panel) continue;
                bool isOpen = panel->IsOpen();
                if (ImGui::MenuItem(panel->GetName(), nullptr, &isOpen))
                {
                    panel->SetOpen(isOpen);
                    EditorSettings::Get().Panels[panel->GetName()] = isOpen;
                    EditorSettings::Get().Save();
                }
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Tools"))
        {
            std::string bridgeLabel = "Agent Bridge (Port " + std::to_string(panels.agentBridgePort) + ")";
            if (ImGui::MenuItem(bridgeLabel.c_str(), nullptr, panels.isAgentBridgeRunning))
            {
                if (panels.onToggleAgentBridge)
                    panels.onToggleAgentBridge();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Theme"))
        {
            EditorTheme currentTheme = GetCurrentTheme();
            auto ThemeItem = [&](const char* name, EditorTheme theme) {
                bool selected = (currentTheme == theme);
                if (ImGui::MenuItem(name, nullptr, selected))
                {
                    ApplyTheme(theme);
                    EditorSettings::Get().Theme = static_cast<int>(theme);
                    EditorSettings::Get().Save();
                }
            };

            ThemeItem("Deep Slate (Midnight)", EditorTheme::DeepSlate);
            ThemeItem("Tokyo Night (Violet)", EditorTheme::TokyoNight);
            ThemeItem("Catppuccin (Mocha)", EditorTheme::Catppuccin);
            ThemeItem("Obsidian (Carbon)", EditorTheme::ObsidianCarbon);
            ThemeItem("Warm Charcoal (Amber)", EditorTheme::WarmCharcoal);

            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }

    StandaloneExporter::DrawModal();
}
