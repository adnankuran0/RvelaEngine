#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "Core/Layer.h"
#include "Render/EditorCamera.h"
#include "SelectionManager.h"
#include "Asset/AssetImportPipeline.h"
#include "GUI/Style.h"
#include "GUI/MenuBar.h"
#include "GUI/ToolBar.h"
#include "GUI/Dockspace.h"
#include "GUI/Viewport.h"
#include "Agent/AgentBridge.h"
#include "GUI/Panels/SceneHierarchyPanel.h"
#include "GUI/Panels/InspectorPanel.h"
#include "GUI/Panels/TerrainPanel.h"
#include "GUI/Panels/AssetBrowserPanel.h"
#include "GUI/Panels/MixerPanel.h"
#include "GUI/Panels/EnvironmentPanel.h"
#include "GUI/Panels/AnimatorPanel.h"
#include "GUI/Panels/AnimationTreePanel.h"
#include "GUI/Panels/ConsolePanel.h"
#include "GUI/Panels/ProjectSelectorPanel.h"
#include "GUI/Panels/ProjectSettingsPanel.h"
#include "GUI/Panels/ImportSettingsPanel.h"
#include "GUI/Panels/MaterialEditorPanel.h"
#include "GUI/Panels/ProfilerPanel.h"
#include <Renderer/RenderPipeline.h>
#include "Scene/Scene.h"

namespace rv {

class Engine;

class EditorLayer : public Layer
{
public:
    EditorLayer(rv::Engine* engine);
    ~EditorLayer();

    void OnAttach() override;
    void OnDetach() override;
    void OnUpdate() override;
    void OnRender() override;
    void OnFixedUpdate() override;
    void OnLateUpdate() override;
    void OnEvent(Event& event) override;
    void Render();

    EditorCamera& GetEditorCamera() { return m_EditorCamera; }
    SelectionManager& GetSelectionManager() noexcept { return m_SelectionManager; }
    void ResetLayout();
    void ToggleMaximizeViewport();
    bool IsViewportMaximized() const { return m_ViewportMaximized; }

    bool OpenProject(const std::string& projectFilePath);
    void ConfigureAgentBridge(bool autoStart, uint16_t port = AgentBridge::DEFAULT_PORT)
    {
        m_AutoStartAgentBridge = autoStart;
        m_AgentBridgePort = port;
    }
    void SetInitialProjectPath(const std::string& projectFilePath) { m_InitialProjectPath = projectFilePath; }
    void SetHeadless(bool headless) noexcept { m_Headless = headless; }
    void ToggleAgentBridge();
    bool IsAgentBridgeRunning() const noexcept { return m_AgentBridge.IsRunning(); }
    uint16_t GetAgentBridgePort() const noexcept { return m_AgentBridgePort; }


private:
    void UpdateWindowMode();
    void HandleShortcuts();
    bool IsCursorOverViewport() const;

    MenuBar m_MenuBar;
    ToolBar m_ToolBar;
    Dockspace m_Dockspace;
    SceneHierarchyPanel m_SceneHierarchyPanel;
    InspectorPanel m_InspectorPanel;
    TerrainPanel m_TerrainPanel;
    EnvironmentPanel m_EnvironmentPanel;
    AssetBrowserPanel m_AssetBrowserPanel;
    MixerPanel m_MixerPanel;
    AnimatorPanel m_AnimatorPanel;
    AnimationTreePanel m_AnimationTreePanel;
    ConsolePanel m_ConsolePanel;
    ProjectSelectorPanel m_ProjectSelectorPanel;
    ProjectSettingsPanel m_ProjectSettingsPanel;
    ImportSettingsPanel m_ImportSettingsPanel;
    MaterialEditorPanel m_MaterialEditorPanel;
    ProfilerPanel m_ProfilerPanel;
    Viewport m_Viewport;
    std::vector<EditorPanel*> m_DockPanels;
    bool m_ViewportMaximized = false;
    std::unordered_map<EditorPanel*, bool> m_SavedPanelOpenStates;

    RenderPassHandle m_GizmoPass;
    RenderPassHandle m_SelectedEntityMaskPass;
    RenderPassHandle m_OutlinePass;

    AssetImportPipeline m_AssetImportPipeline;
    EditorCamera m_EditorCamera;
    SelectionManager m_SelectionManager;
    rv::Engine* m_Engine;
    bool m_ShowUI = true;
    bool m_ShowGrid = true;
    EditorCamera::NavigationMode m_EditorCameraNavigation = EditorCamera::NavigationMode::None;
    bool m_RightClickPending = false;
    glm::vec2 m_RightClickStartPos{ 0.0f, 0.0f };

    bool m_LauncherMode = true;
    bool m_SavedMaximized = true;
    int  m_SavedX = 100, m_SavedY = 100;
    int  m_SavedW = 1600, m_SavedH = 900;
    std::string m_LastWindowTitle;

    SceneState m_PrevSceneState = SceneState::EDIT;
    std::string m_CurrentScenePath;
    uint64_t m_LastActiveSceneInstanceId = 0;

    struct SavedPlayCameraState
    {
        glm::vec3 position{ 0.0f, 2.0f, 5.0f };
        glm::vec3 targetPosition{ 0.0f, 2.0f, 5.0f };
        glm::vec3 orbitTarget{ 0.0f, 0.0f, 0.0f };
        float orbitDistance{ 5.0f };
        float yaw{ -90.0f };
        float pitch{ 0.0f };
        glm::vec3 front{ 0.0f, 0.0f, -1.0f };
        glm::vec3 up{ 0.0f, 1.0f, 0.0f };
        glm::vec3 right{ 1.0f, 0.0f, 0.0f };
    };
    SavedPlayCameraState m_PlayModeSavedCamera;
    bool m_HasPlayModeSavedCamera = false;

    AgentBridge m_AgentBridge;
    bool m_AutoStartAgentBridge = false;
    bool m_Headless = false;
    uint16_t m_AgentBridgePort = AgentBridge::DEFAULT_PORT;
    std::string m_InitialProjectPath;
};

}
