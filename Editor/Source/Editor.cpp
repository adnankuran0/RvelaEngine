#include "editorpch.h"
#include "Core/Window.h"
#include "Editor.h"
#include "EditorLayer.h"
#include "GUI/EditorConsoleSink.h"
#include "Core/Log.h"

Editor::Editor(const EditorLaunchOptions& options)
    : m_Engine(options.headless
        ? rv::WindowData("Rvela Engine (Headless)", 1280, 720, false, false)
        : rv::WindowData("Rvela Engine", 820, 540, false, true))
{
    auto editorSink = rv::EditorConsoleSink::GetShared();
    editorSink->set_pattern("[%T] [%^%l%$] %v");
    rv::RvelaLog::AddSink(editorSink);
    rv::RvelaLog::SetLuaLogCallback([](const std::string& text) {
        rv::EditorConsoleSink::Get().LogLua(text);
    });

    m_Engine.SetMode(rv::EngineMode::EDITOR);
    rv::EditorLayer* editorLayer = new rv::EditorLayer(&m_Engine);
    editorLayer->SetHeadless(options.headless);
    editorLayer->ConfigureAgentBridge(options.enableAgentBridge, options.agentBridgePort);
    if (!options.projectPath.empty())
        editorLayer->SetInitialProjectPath(options.projectPath);
    m_Engine.SetCameraOverride(&editorLayer->GetEditorCamera());
    m_Engine.PushLayer(editorLayer);

}

void Editor::Run()
{
    m_Engine.Run();
}
