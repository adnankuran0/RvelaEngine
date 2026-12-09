#include "editorpch.h"
#include "EditorLayer.h"
#include "Asset/AssetManager.h"
#include "Scene/Entity.h"
#include "Core/Engine.h"
#include "GLFW/glfw3.h"
#include "ImGui/imgui.h"
#include "ImGui/imgui_impl_glfw.h"
#include "ImGui/imgui_impl_opengl3.h"
#include "Renderer/RenderLayer.h"
#include <Render/OutlinePass.h>
#include <Render/SelectedEntityMaskPass.h>
#include <Render/GizmoPass.h>
#include "Input/Input.h"
#include "EditorUtils.h"
#include "GUI/EditorFileDialog.h"
#include "Scene/Components/TransformComponent.h"
#include "AssetImporters/PrefabImporter.h"
#include "AssetImporters/ModelImporter.h"
#include "AssetImporters/TextureImporter.h"
#include "AssetImporters/MeshImporter.h"
#include <memory>
#include "Event/Event.h"
#include "Event/KeyEvents.h"
#include "Event/MouseEvents.h"
#include <Event/WindowEvents.h>
#include <Render/IconLibrary.h>
#include "EditorSettings.h"
#include "EditorSelection.h"
#include "Commands/CommandHistory.h"
#include "Commands/EntityLifecycleCommands.h"
#include "Asset/Types/ShaderAsset.h"

using namespace rv;

EditorLayer::EditorLayer(rv::Engine* engine)
    : m_Engine(engine)
{
    m_LauncherMode = !ProjectManager::IsProjectLoaded();

    m_DockPanels = {
        &m_Viewport,
        &m_SceneHierarchyPanel,
        &m_InspectorPanel,
        &m_AssetBrowserPanel,
        &m_ConsolePanel,
        &m_MixerPanel,
        &m_EnvironmentPanel,
        &m_AnimatorPanel,
        &m_ImportSettingsPanel,
        &m_MaterialEditorPanel,
        &m_ProjectSettingsPanel,
        &m_ProfilerPanel
    };
}

EditorLayer::~EditorLayer()
{
}


void EditorLayer::OnAttach()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

    if (io.IniFilename)
    {
        std::error_code ec;
        if (!std::filesystem::exists(io.IniFilename, ec) || std::filesystem::file_size(io.IniFilename, ec) == 0)
        {
            Dockspace::ResetLayout();
        }
    }

    ImGui::StyleColorsDark();

    ImGuiStyle& style = ImGui::GetStyle();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        style.WindowRounding = 0.0f;
        style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    }

    if (!m_Engine || !m_Engine->GetWindow().GetGLFWWindow())
    {
        LOG_ERROR("Error: Engine or Window is null!");
        return;
    }
    ImGui_ImplGlfw_InitForOpenGL(m_Engine->GetWindow().GetGLFWWindow(), true);
    ImGui_ImplOpenGL3_Init("#version 460");

    EditorSettings::Get().Load();
    EditorSettings::Get().ApplyToCamera(m_EditorCamera);
    EditorSettings::Get().ApplyToViewport(m_Viewport);

    for (EditorPanel* panel : m_DockPanels)
    {
        auto it = EditorSettings::Get().Panels.find(panel->GetName());
        if (it != EditorSettings::Get().Panels.end())
        {
            panel->SetOpen(it->second);
        }
    }

    SetStyle(static_cast<EditorTheme>(EditorSettings::Get().Theme));

    m_GizmoPass = m_Engine->GetRenderLayer().PushRenderPass(std::make_unique<GizmoPass>());
    m_SelectedEntityMaskPass = m_Engine->GetRenderLayer().PushRenderPass(std::make_unique<SelectedEntityMaskPass>());
    m_OutlinePass = m_Engine->GetRenderLayer().PushRenderPass(std::make_unique<OutlinePass>());

    m_SelectionManager = SelectionManager(&m_Engine->GetRenderLayer());
    m_Viewport.SetEditorCamera(&m_EditorCamera);
    m_Viewport.SetSelectionManager(&m_SelectionManager);

    m_AssetImportPipeline.RegisterImporter(std::make_unique<ModelImporter>());
    m_AssetImportPipeline.RegisterImporter(std::make_unique<TextureImporter>());

    if (ProjectManager::IsProjectLoaded())
    {
        if (m_AssetImportPipeline.CheckAndReimportModifiedAssets(AssetManager::Get().GetRegistry(), true))
        {
            AssetManager::Get().GetRegistry().Scan(ProjectManager::GetAssetDirectory());
        }
    }

    IconLibrary::Init();

}

void EditorLayer::OnDetach()
{
    if (!m_CurrentScenePath.empty())
    {
        EditorSettings::Get().SaveCameraForScene(m_CurrentScenePath, m_EditorCamera);
    }
    for (EditorPanel* panel : m_DockPanels)
    {
        EditorSettings::Get().Panels[panel->GetName()] = panel->IsOpen();
    }
    EditorSettings::Get().UpdateFromCamera(m_EditorCamera);
    EditorSettings::Get().UpdateFromViewport(m_Viewport);
    EditorSettings::Get().Save();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void EditorLayer::OnUpdate()
{
    auto& activeScene = m_Engine->GetActiveScene();
    SceneState currentSceneState = activeScene.GetState();
    uint64_t currentSceneInstanceId = activeScene.GetInstanceId();

    bool sceneChanged = (currentSceneInstanceId != m_LastActiveSceneInstanceId);
    bool stoppedPlay = (m_PrevSceneState != SceneState::EDIT && currentSceneState == SceneState::EDIT);

    if (m_PrevSceneState == SceneState::EDIT && currentSceneState == SceneState::PLAY)
    {
        m_PlayModeSavedCamera.position = m_EditorCamera.Position;
        m_PlayModeSavedCamera.targetPosition = m_EditorCamera.targetPosition;
        m_PlayModeSavedCamera.orbitTarget = m_EditorCamera.orbitTarget;
        m_PlayModeSavedCamera.orbitDistance = m_EditorCamera.orbitDistance;
        m_PlayModeSavedCamera.yaw = m_EditorCamera.Yaw;
        m_PlayModeSavedCamera.pitch = m_EditorCamera.Pitch;
        m_PlayModeSavedCamera.front = m_EditorCamera.Front;
        m_PlayModeSavedCamera.up = m_EditorCamera.Up;
        m_PlayModeSavedCamera.right = m_EditorCamera.Right;
        m_HasPlayModeSavedCamera = true;
    }
    else if (stoppedPlay)
    {
        if (m_HasPlayModeSavedCamera)
        {
            m_EditorCamera.Position = m_PlayModeSavedCamera.position;
            m_EditorCamera.targetPosition = m_PlayModeSavedCamera.targetPosition;
            m_EditorCamera.orbitTarget = m_PlayModeSavedCamera.orbitTarget;
            m_EditorCamera.orbitDistance = m_PlayModeSavedCamera.orbitDistance;
            m_EditorCamera.Yaw = m_PlayModeSavedCamera.yaw;
            m_EditorCamera.Pitch = m_PlayModeSavedCamera.pitch;
            m_EditorCamera.Front = m_PlayModeSavedCamera.front;
            m_EditorCamera.Up = m_PlayModeSavedCamera.up;
            m_EditorCamera.Right = m_PlayModeSavedCamera.right;
            m_EditorCamera.ResetMotion();
            m_EditorCamera.UpdateFrustum();
            m_HasPlayModeSavedCamera = false;
        }
    }
    m_PrevSceneState = currentSceneState;
    m_LastActiveSceneInstanceId = currentSceneInstanceId;

    if (ProjectManager::IsProjectLoaded() && currentSceneState == SceneState::EDIT && !activeScene.isLoading)
    {
        if (sceneChanged || stoppedPlay)
        {
            EditorUtils::BakeAllEnvironment(activeScene);
        }
    }

    if (currentSceneState == SceneState::EDIT)
    {
        m_EditorCamera.Update(m_EditorCameraNavigation);

        std::string currentScenePath = activeScene.GetPath();
        if (currentScenePath != m_CurrentScenePath)
        {
            if (!m_CurrentScenePath.empty())
            {
                EditorSettings::Get().SaveCameraForScene(m_CurrentScenePath, m_EditorCamera);
            }
            m_CurrentScenePath = currentScenePath;
            if (!m_CurrentScenePath.empty())
            {
                EditorSettings::Get().LoadCameraForScene(m_CurrentScenePath, m_EditorCamera);
            }
        }
    }

    auto& reg = m_Engine->GetActiveScene().GetRegistry();
    EditorSelection::Get().Validate(reg);

    static_cast<SelectedEntityMaskPass*>(m_Engine->GetRenderLayer().GetRenderPass(m_SelectedEntityMaskPass))->SetSelectedEntities(EditorSelection::Get().GetSelectedEntities());
    static_cast<OutlinePass*>(m_Engine->GetRenderLayer().GetRenderPass(m_OutlinePass))->SetHasSelection(!EditorSelection::Get().IsEmpty());
   
    ShaderAsset::CheckHotReload();

    if (ProjectManager::IsProjectLoaded() && m_Engine->GetActiveScene().GetState() == SceneState::EDIT)
    {
        if (m_AssetImportPipeline.CheckAndReimportModifiedAssets(AssetManager::Get().GetRegistry()))
        {
            AssetBrowserPanel::RequestRefresh();
        }
    }

    HandleShortcuts();

    if (!ProjectManager::IsProjectLoaded())
    {
        std::string title = "Rvela Engine";
        if (title != m_LastWindowTitle)
        {
            m_LastWindowTitle = title;
            m_Engine->GetWindow().SetTitle(title);
        }
    }
    else
    {
        auto& scene = m_Engine->GetActiveScene();
        std::string sceneName = scene.GetName().empty() ? "Untitled" : scene.GetName();
        std::string title = "Rvela Engine - [" + ProjectManager::GetActiveProject()->name + "] - " + sceneName;
        if (scene.IsDirty())
            title += "*";

        if (title != m_LastWindowTitle)
        {
            m_LastWindowTitle = title;
            m_Engine->GetWindow().SetTitle(title);
        }
    }
}

void EditorLayer::OnRender()
{
    Render();
}

void EditorLayer::OnFixedUpdate()
{
}

void EditorLayer::OnLateUpdate()
{
}

bool EditorLayer::IsCursorOverViewport() const
{
    GLFWwindow* window = m_Engine->GetWindow().GetGLFWWindow();
    if (!window)
        return false;

    double cursorX = 0.0;
    double cursorY = 0.0;
    int windowX = 0;
    int windowY = 0;
    glfwGetCursorPos(window, &cursorX, &cursorY);
    glfwGetWindowPos(window, &windowX, &windowY);

    return m_Viewport.ContainsPoint(glm::vec2(
        static_cast<float>(cursorX + windowX),
        static_cast<float>(cursorY + windowY)));
}

void EditorLayer::OnEvent(Event& event)
{
    switch (event.GetEventType())
    {
    case EventType::MouseButtonPressed:
    {
        if (m_Engine->GetActiveScene().GetState() == SceneState::EDIT)
        {
            if (auto* mouseEvent = static_cast<MouseButtonPressedEvent*>(&event))
            {
                EditorCamera::NavigationMode requestedMode = EditorCamera::NavigationMode::None;
                if (mouseEvent->GetMouseCode() == MouseCode::ButtonRight)
                {
                    if (IsCursorOverViewport())
                    {
                        m_RightClickPending = true;
                        ImVec2 mp = ImGui::GetIO().MousePos;
                        m_RightClickStartPos = glm::vec2(mp.x, mp.y);
                    }
                }
                else if (mouseEvent->GetMouseCode() == MouseCode::ButtonMiddle)
                    requestedMode = EditorCamera::NavigationMode::Pan;
                else if (mouseEvent->GetMouseCode() == MouseCode::ButtonLeft &&
                    (Input::IsKeyPressed(KeyCode::LeftAlt) || Input::IsKeyPressed(KeyCode::RightAlt)))
                {
                    const entt::entity selected = EditorSelection::Get().GetPrimary();
                    const auto& registry = m_Engine->GetActiveScene().GetRegistry();
                    if (m_EditorCameraNavigation == EditorCamera::NavigationMode::None &&
                        selected != entt::null && selected != m_Engine->GetActiveScene().GetRootEntity() &&
                        registry.valid(selected) && registry.any_of<TransformComponent>(selected) && IsCursorOverViewport())
                    {
                        requestedMode = EditorCamera::NavigationMode::Orbit;
                        m_EditorCamera.SetOrbitTarget(registry.get<TransformComponent>(selected).GetWorldPosition());
                    }
                }

                if (requestedMode != EditorCamera::NavigationMode::None &&
                    m_EditorCameraNavigation == EditorCamera::NavigationMode::None && IsCursorOverViewport())
                {
                    m_EditorCameraNavigation = requestedMode;
                    m_EditorCamera.BeginMouseCapture(m_Engine->GetWindow().GetGLFWWindow());
                    event.Handled = true;
                }
            }
        }
        if (m_Engine->GetActiveScene().GetState() == SceneState::PLAY && !Input::IsMouseCaptured())
        {
            if (!IsCursorOverViewport())
                Input::SetGameplayInputEnabled(false);
        }
        break;
    }
    case EventType::MouseButtonReleased:
    {
        if (m_Engine->GetActiveScene().GetState() == SceneState::EDIT)
        {
            if (auto* mouseEvent = static_cast<MouseButtonReleasedEvent*>(&event))
            {
                if (m_RightClickPending && mouseEvent->GetMouseCode() == MouseCode::ButtonRight)
                {
                    m_RightClickPending = false;
                    m_Viewport.OpenContextMenu(ImVec2(m_RightClickStartPos.x, m_RightClickStartPos.y));
                }

                const bool releasedNavigationButton =
                    (m_EditorCameraNavigation == EditorCamera::NavigationMode::FreeLook && mouseEvent->GetMouseCode() == MouseCode::ButtonRight) ||
                    (m_EditorCameraNavigation == EditorCamera::NavigationMode::Orbit && mouseEvent->GetMouseCode() == MouseCode::ButtonLeft) ||
                    (m_EditorCameraNavigation == EditorCamera::NavigationMode::Pan && mouseEvent->GetMouseCode() == MouseCode::ButtonMiddle);
                if (releasedNavigationButton)
                {
                    m_EditorCameraNavigation = EditorCamera::NavigationMode::None;
                    m_EditorCamera.EndMouseCapture(m_Engine->GetWindow().GetGLFWWindow());
                    event.Handled = true;
                }
            }
        }
        break;
    }
    case EventType::MouseMoved:
    {
        if (MouseMovedEvent* mouseEvent = static_cast<MouseMovedEvent*>(&event))
        {
            if (m_Engine->GetActiveScene().GetState() == SceneState::EDIT)
            {
                if (m_RightClickPending)
                {
                    ImVec2 curMp = ImGui::GetIO().MousePos;
                    glm::vec2 curPos(curMp.x, curMp.y);
                    if (glm::distance(curPos, m_RightClickStartPos) > 4.0f)
                    {
                        m_RightClickPending = false;
                        m_EditorCameraNavigation = EditorCamera::NavigationMode::FreeLook;
                        m_EditorCamera.BeginMouseCapture(m_Engine->GetWindow().GetGLFWWindow());
                    }
                }

                if (m_EditorCameraNavigation != EditorCamera::NavigationMode::None)
                {
                    m_EditorCamera.OnMouseMoved(
                        mouseEvent->GetX(),
                        mouseEvent->GetY(),
                        m_Engine->GetWindow().GetGLFWWindow(),
                        m_EditorCameraNavigation
                    );
                    event.Handled = true;
                }
            }
        }
        break;
    }
    case EventType::MouseScrolled:
    {
        if (MouseScrolledEvent* scrollEvent = static_cast<MouseScrolledEvent*>(&event))
        {
            if (IsCursorOverViewport())
            {
                m_EditorCamera.ProcessMouseScroll(scrollEvent->GetYOffset());
                event.Handled = true;
            }
        }
        break;
    }
    case EventType::KeyPressed:
    {
        if (m_Engine->GetActiveScene().GetState() == SceneState::EDIT && m_RightClickPending)
        {
            m_RightClickPending = false;
            m_EditorCameraNavigation = EditorCamera::NavigationMode::FreeLook;
            m_EditorCamera.BeginMouseCapture(m_Engine->GetWindow().GetGLFWWindow());
        }
        KeyPressedEvent& keyEvent = static_cast<KeyPressedEvent&>(event);
        if (keyEvent.GetKeyCode() == KeyCode::End)
        {
            LOG_DEBUG("Shaders reloaded.");
            ShaderManager::ReloadAll();
        }
        break;
    }
    case EventType::FileDropped:
    {
        if (FileDroppedEvent* fileEvent = static_cast<FileDroppedEvent*>(&event))
        {
            m_AssetBrowserPanel.HandleFileDrop(*fileEvent, m_AssetImportPipeline);
        }
        break;
    }
    default:
        break;
    }
}

void EditorLayer::UpdateWindowMode()
{
    Window& win = m_Engine->GetWindow();
    const bool loaded = ProjectManager::IsProjectLoaded();

    if (!loaded && !m_LauncherMode)
    {
        m_SavedMaximized = win.IsMaximized();
        if (m_SavedMaximized)
        {
            win.Restore();
        }
        else
        {
            glm::ivec2 pos = win.GetPosition();
            WindowSize sz = win.GetSize();
            m_SavedX = pos.x; m_SavedY = pos.y;
            m_SavedW = sz.width; m_SavedH = sz.height;
        }

        win.SetSize(820, 540);
        win.CenterOnMonitor();
        m_LauncherMode = true;
    }
    else if (loaded && m_LauncherMode)
    {
        win.SetSize(m_SavedW, m_SavedH);
        win.SetPosition(m_SavedX, m_SavedY);
        if (m_SavedMaximized)
            win.Maximize();
        m_LauncherMode = false;
    }
}

void EditorLayer::ResetLayout()
{
    for (EditorPanel* panel : m_DockPanels)
    {
        if (panel == &m_ProjectSettingsPanel)
            panel->Close();
        else
            panel->Open();
    }

    Dockspace::ResetLayout();
}

bool EditorLayer::OpenProject(const std::string& projectFilePath)
{
    if (!m_Engine->LoadProject(projectFilePath))
    {
        return false;
    }

    if (m_AssetImportPipeline.CheckAndReimportModifiedAssets(AssetManager::Get().GetRegistry(), true))
    {
        AssetManager::Get().GetRegistry().Scan(ProjectManager::GetAssetDirectory());
    }

    if (!m_Engine->LoadStartScene())
    {
        return false;
    }

    return true;
}

void EditorLayer::Render()
{
    UpdateWindowMode();

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    const bool gameplayOwnsInput = m_Engine->GetActiveScene().GetState() == SceneState::PLAY && Input::IsGameplayInputEnabled();
    if (gameplayOwnsInput)
        io.ConfigFlags |= ImGuiConfigFlags_NoKeyboard;
    else
        io.ConfigFlags &= ~ImGuiConfigFlags_NoKeyboard;

    if ((gameplayOwnsInput && Input::IsMouseCaptured()) || m_EditorCameraNavigation != EditorCamera::NavigationMode::None)
        io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
    else
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;

    ImGui::NewFrame();

    ImGuiViewport* viewport = ImGui::GetMainViewport();

    bool projectSelected = false;
    if (m_ProjectSelectorPanel.IsOpen())
    {
        projectSelected = m_ProjectSelectorPanel.Draw(m_Engine, this);
        if (projectSelected)
        {
            EditorSelection::Get().Clear();
            ImportSettingsPanel::SetInspectedAsset({});
            MaterialEditorPanel::Reset();
            AssetBrowserPanel::Reset(ProjectManager::GetAssetDirectory());
        }
    }

    if (ProjectManager::IsProjectLoaded())
    {
        EditorPanels panels;
        panels.viewPanels = m_DockPanels;
        panels.projectSettings = &m_ProjectSettingsPanel;
        panels.projectSelector = &m_ProjectSelectorPanel;
        panels.onResetLayout = [this]() { ResetLayout(); };

        m_MenuBar.Draw(m_Engine, m_AssetImportPipeline, panels);
         
        m_ToolBar.Draw(*m_Engine);

        m_Dockspace.Draw();

        m_SceneHierarchyPanel.Draw(m_Engine);

        m_InspectorPanel.Draw(m_Engine);

        m_EnvironmentPanel.Draw(m_Engine);

        m_AssetBrowserPanel.Draw(m_Engine, ProjectManager::GetAssetDirectory(), m_AssetImportPipeline);

        m_MixerPanel.Draw();

        m_AnimatorPanel.Draw(m_Engine);

        m_ConsolePanel.Draw();

        m_ProfilerPanel.Draw();

        m_ProjectSettingsPanel.Draw(m_Engine);

        m_ImportSettingsPanel.Draw(m_AssetImportPipeline);

        m_MaterialEditorPanel.Draw(m_Engine);

        m_Viewport.Draw(m_Engine, m_EditorCameraNavigation == EditorCamera::NavigationMode::Orbit);
    }

    EditorFileDialog::Draw();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        GLFWwindow* backup_current_context = glfwGetCurrentContext();
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
        glfwMakeContextCurrent(backup_current_context);
    }
}

void EditorLayer::HandleShortcuts()
{
    if (m_Engine->GetActiveScene().GetState() == SceneState::PLAY && Input::IsGameplayInputEnabled())
        return;

    if (ImGui::GetIO().WantTextInput)
        return;

    bool isCtrl = Input::IsKeyPressed(KeyCode::LeftControl) || Input::IsKeyPressed(KeyCode::RightControl);
    bool isShift = Input::IsKeyPressed(KeyCode::LeftShift) || Input::IsKeyPressed(KeyCode::RightShift);
    bool isAlt = Input::IsKeyPressed(KeyCode::LeftAlt) || Input::IsKeyPressed(KeyCode::RightAlt);

    const bool isEditMode = (m_Engine->GetActiveScene().GetState() == SceneState::EDIT);

    if (isCtrl)
    {
        if (Input::IsKeyJustPressed(KeyCode::F5))
        {
            std::string err;
            if (!EditorUtils::LaunchActiveProject(*m_Engine, &err))
            {
                LOG_ERROR("Failed to launch runtime: {}", err);
            }
        }
        if (isAlt)
        {
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::M))
            {
                EditorUtils::AlignSelectedWithView(*m_Engine);
            }
        }
        else if (isShift)
        {
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::S))
            {
                EditorUtils::SaveSceneAs(*m_Engine);
            }
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::Z))
            {
                CommandHistory::Get().Redo();
            }
        }
        else
        {
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::Z))
            {
                CommandHistory::Get().Undo();
            }
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::Y))
            {
                CommandHistory::Get().Redo();
            }
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::S))
            {
                EditorUtils::SaveScene(*m_Engine);
                m_Engine->GetProjectManager().SaveActiveProject();
            }
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::O))
            {
                EditorUtils::OpenScene(*m_Engine);
            }
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::N))
            {
                EditorUtils::CreateScene(*m_Engine);
                CommandHistory::Get().Clear();
            }
            if (isEditMode && Input::IsKeyJustPressed(KeyCode::D))
            {
                if (!EditorSelection::Get().IsEmpty())
                {
                    auto& scene = m_Engine->GetActiveScene();
                    auto& reg = scene.GetRegistry();
                    auto rootEntity = scene.GetRootEntity();
                    const auto& selected = EditorSelection::Get().GetSelectedEntities();
                    entt::entity primary = EditorSelection::Get().GetPrimary();

                    auto isDescendantOfAny = [&](entt::entity e, const std::vector<entt::entity>& entityList) -> bool {
                        entt::entity cur = e;
                        while (cur != entt::null && reg.valid(cur) && scene.HasComponent<SceneTreeComponent>(cur)) {
                            entt::entity parent = scene.GetComponent<SceneTreeComponent>(cur).parent;
                            if (parent == entt::null || parent == rootEntity) break;
                            if (std::find(entityList.begin(), entityList.end(), parent) != entityList.end()) return true;
                            cur = parent;
                        }
                        return false;
                    };

                    std::vector<entt::entity> newSelection;
                    entt::entity newPrimary = entt::null;
                    for (auto e : selected)
                    {
                        if (e != entt::null && reg.valid(e) && !isDescendantOfAny(e, selected))
                        {
                            Entity duplicated = scene.DuplicateEntity(e);
                            if (duplicated.GetHandle() != entt::null)
                            {
                                newSelection.push_back(duplicated.GetHandle());
                                if (e == primary)
                                    newPrimary = duplicated.GetHandle();
                            }
                        }
                    }

                    if (!newSelection.empty())
                    {
                        CommandHistory::Get().Execute(std::make_unique<DuplicateEntityCommand>(&scene, newSelection));
                        EditorSelection::Get().SetSelection(newSelection, newPrimary);
                    }
                }
            }
        }
    }
    else
    {
        if (Input::IsKeyJustPressed(KeyCode::Delete))
        {
            auto& scene = m_Engine->GetActiveScene();
            const auto& selected = EditorSelection::Get().GetSelectedEntities();
            if (!selected.empty())
            {
                auto cmd = std::make_unique<DeleteEntityCommand>(&scene, selected);
                CommandHistory::Get().Execute(std::move(cmd));
            }
        }

        if (Input::IsKeyJustPressed(KeyCode::F))
        {
            if (!EditorSelection::Get().IsEmpty())
            {
                auto& scene = m_Engine->GetActiveScene();
                auto& reg = scene.GetRegistry();
                glm::vec3 minBound(FLT_MAX);
                glm::vec3 maxBound(-FLT_MAX);
                bool hasBounds = false;

                for (auto e : EditorSelection::Get().GetSelectedEntities())
                {
                    if (e != entt::null && reg.valid(e) && reg.any_of<TransformComponent>(e))
                    {
                        auto& tc = reg.get<TransformComponent>(e);
                        glm::vec3 pos = tc.GetWorldPosition();
                        glm::vec3 scale = glm::max(glm::abs(tc.GetWorldScale()), glm::vec3(0.5f));
                        minBound = glm::min(minBound, pos - scale * 0.5f);
                        maxBound = glm::max(maxBound, pos + scale * 0.5f);
                        hasBounds = true;
                    }
                }

                if (hasBounds)
                {
                    glm::vec3 center = (minBound + maxBound) * 0.5f;
                    float radius = glm::length(maxBound - minBound) * 0.5f;
                    float distance = std::clamp(radius * 2.5f + 1.0f, 3.0f, 100.0f);
                    m_EditorCamera.Focus(center, distance);
                }
            }
        }

        if (Input::IsKeyJustPressed(KeyCode::G))
        {
            bool newState = !m_Viewport.GetDrawGizmos();
            m_Viewport.SetDrawGizmos(newState);
            GizmoPass::s_Enabled = newState;
            EditorSettings::Get().UpdateFromViewport(m_Viewport);
            EditorSettings::Get().Save();
        }

        if (Input::IsKeyJustPressed(KeyCode::Escape))
        {
            EditorSelection::Get().Clear();
        }

        if (isEditMode && Input::IsKeyJustPressed(KeyCode::PageDown))
        {
            EditorUtils::SnapSelectedToFloor(*m_Engine, false);
        }

        if (Input::IsKeyJustPressed(KeyCode::F5))
        {
            auto& sm = m_Engine->GetSceneManager();
            if (m_Engine->GetActiveScene().GetState() == SceneState::PLAY)
                sm.StopScene();
            else
                sm.PlayScene();
        }
        if (Input::IsKeyJustPressed(KeyCode::F6))
        {
            m_Engine->GetSceneManager().PauseScene();
        }
        if (Input::IsKeyJustPressed(KeyCode::F7))
        {
            m_Engine->GetSceneManager().StopScene();
            EditorSelection::Get().Clear();
            CommandHistory::Get().SetCurrentScene(&m_Engine->GetActiveScene());
        }
    }

    

}
