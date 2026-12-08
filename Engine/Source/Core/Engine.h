#pragma once
#include "Core/Window.h"
#include "Renderer/Renderer.h"
#include "Scene/SceneManager.h"
#include "Core/ProjectManager.h"
#include "Physics/PhysicsEngine.h"
#include "LayerStack.h"
#include "Asset/AssetRegistry.h"


namespace rv {

class Camera;
class ICamera;
class RenderLayer;

enum class EngineMode
{
	RUNTIME,
	EDITOR
};

class Engine
{
public:
	Engine();
	Engine(const WindowData& windowData);
	~Engine();

	void Run();
	void FixedUpdate();
	void Update();
	void LateUpdate();
	void Render();
	void Shutdown();
	void Quit() noexcept;
	bool IsRunning() const noexcept { return m_IsRunning; }

	void PushLayer(Layer* layer);
	void PopLayer(Layer* layer);

	inline static Engine* Get() noexcept { return s_Instance; }
	Window& GetWindow() noexcept { return m_Window; }
	Scene& GetActiveScene() noexcept { return m_SceneManager.GetActiveScene(); }
	ProjectManager& GetProjectManager() noexcept { return m_ProjectManager; }
	SceneManager& GetSceneManager() noexcept { return m_SceneManager; }

	bool LoadProject(const std::string& projectFilePath);
	bool LoadStartScene();
	bool OpenProject(const std::string& projectFilePath);

	void SetCameraOverride(Camera* camera) noexcept { m_CameraOverride = camera; }
	Camera* GetCameraOverride() const noexcept { return m_CameraOverride; }
	Camera* GetCamera() noexcept;

	void SetMode(EngineMode mode) noexcept { m_Mode = mode; }
	EngineMode GetMode() const noexcept { return m_Mode; }
	bool IsEditorMode() const noexcept { return m_Mode == EngineMode::EDITOR; }

	RenderLayer& GetRenderLayer() noexcept { return *m_RenderLayer; }

private:

	LayerStack m_LayerStack;

	RenderLayer* m_RenderLayer;

	void HandleEvents() noexcept;
	void InitResourcePaths();

	bool m_IsRunning = true;
	bool m_IsShutdown = false;

	static Engine* s_Instance;
	Camera* m_CameraOverride = nullptr;
	EngineMode m_Mode = EngineMode::RUNTIME;
	Window m_Window;
	Renderer m_Renderer;
	ProjectManager m_ProjectManager;
	SceneManager m_SceneManager;
	AssetRegistry m_AssetRegistry;
	PhysicsEngine m_PhysicsEngine;

};

}