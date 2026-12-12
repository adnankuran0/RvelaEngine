#pragma once
#include <string>
#include <cstdint>
#include "glm/fwd.hpp"
struct GLFWwindow;
struct GLFWcursor;

namespace rv { 

enum class WindowMode;
struct ProjectSettings;

enum class CursorShape
{
	Arrow = 0,
	IBeam,
	Crosshair,
	Hand,
	HResize,
	VResize
};

struct WindowSize
{
	int width, height;

	WindowSize() noexcept :width(0), height(0) {}
	WindowSize(int width, int height) noexcept
		: width(width < 0 ? 0 : width), height(height < 0 ? 0 : height) {
	}
};

struct WindowData
{
	std::string title;
	WindowSize size;
	bool maximized = true;
	bool startVisible = true;

	WindowData() noexcept : title("Rvela Engine"), size(1920, 1080), maximized(true), startVisible(true) {}
	WindowData(const std::string& title, int width, int height, bool maximized = true, bool startVisible = true) noexcept
		: title(title), size(width, height), maximized(maximized), startVisible(startVisible) {}
};

class Window
{
public:
	Window() noexcept;
	Window(const WindowData& data) noexcept;
	Window(const std::string& title, int width, int height, bool maximized = true) noexcept;
	~Window();

	Window(Window&& other) noexcept;
	Window& operator=(Window&& other) noexcept;
	Window(const Window&) = delete;
	Window& operator=(const Window&) = delete;

	static Window Create();
	static Window Create(const std::string& title, int width, int height, bool maximized = true);
	void Init();

	GLFWwindow* GetGLFWWindow() const noexcept
	{
		return m_Window;
	}

	const std::string& GetTitle() const noexcept
	{
		return m_WindowData.title;
	}
	void SetTitle(const std::string& title);

	WindowSize GetSize() noexcept; 
	void SetSize(int width, int height);
	void SetPosition(int x, int y);
	void CenterOnMonitor();
	glm::ivec2 GetPosition() const;
	bool IsMaximized() const;
	void Maximize();
	void Restore();
	void Show();
	void Close();
	void Shutdown();

	void SetVSync(bool vsync);
	bool IsVSync() const noexcept { return m_VSync; }
	void SetResizable(bool resizable);
	void SetBorderless(bool borderless);
	void SetWindowMode(WindowMode mode);
	void ApplySettings(const ProjectSettings& settings);

	bool SetIcon(const std::string& iconPath);
	bool SetIconFromMemory(const uint8_t* data, size_t size);
	void ResetIcon();

	bool SetCursorIcon(const std::string& cursorPath, int hotX = 0, int hotY = 0);
	bool SetCursorIconFromMemory(const uint8_t* data, size_t size, int hotX = 0, int hotY = 0);
	void SetStandardCursor(CursorShape shape);
	void ResetCursor();

	void SwapBuffers();
	
private:
	GLFWwindow* m_Window{};
	GLFWcursor* m_CustomCursor = nullptr;
#if defined(_WIN32)
	void* m_CustomHIcon = nullptr;
#endif
	WindowData m_WindowData;
	bool m_VSync = true;
	bool m_Borderless = false;
	bool m_Resizable = true;

	void SetCallbacks() noexcept;

	static void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) noexcept;
	static void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods) noexcept;
	static void MouseMovedCallback(GLFWwindow* window, double xpos, double ypos) noexcept;
	static void MouseScrolledCallback(GLFWwindow* window, double xoffset, double yoffset) noexcept;
	static void FramebufferSizeCallback(GLFWwindow* window, int width, int height) noexcept;
	static void WindowFocusCallback(GLFWwindow* window, int focused) noexcept;
	static void FileDropCallback(GLFWwindow* window, int pathCount, const char* paths[]) noexcept;
	static void CharCallback(GLFWwindow* window, unsigned int codepoint) noexcept;

};

}
