#pragma once

#include <glm/glm.hpp>
#include "KeyCodes.h"
#include "MouseCodes.h"
#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>

namespace rv {

class Input
{
public:
    static constexpr size_t MAX_KEYS = 512;
    static constexpr size_t MAX_MOUSE_BUTTONS = 16;

    enum class MouseMode
    {
        VISIBLE,
        HIDDEN,
        CAPTURED
    };

    static void BeginFrame() noexcept;
    static void Update() noexcept;

    static void OnKeyPressed(int key) noexcept;
    static void OnKeyReleased(int key) noexcept;
    static void OnMouseButtonPressed(int button) noexcept;
    static void OnMouseButtonReleased(int button) noexcept;
    static void OnMouseMoved(float xpos, float ypos) noexcept;
    static void OnMouseScrolled(float xOffset, float yOffset) noexcept;
    static void OnCharTyped(unsigned int codepoint) noexcept;
    static const std::vector<uint32_t>& GetTypedCharacters() noexcept;

    static bool IsKeyPressed(KeyCode key) noexcept;
    static bool IsKeyJustPressed(KeyCode key) noexcept;
    static bool IsKeyJustReleased(KeyCode key) noexcept;

    static bool IsMouseButtonPressed(MouseCode button) noexcept;
    static bool IsMouseButtonJustPressed(MouseCode button) noexcept;
    static bool IsMouseButtonJustReleased(MouseCode button) noexcept;

    static void SetMouseMode(MouseMode mode) noexcept;
    static void ForceMouseMode(MouseMode mode) noexcept;
    static void SetGameplayInputEnabled(bool enabled) noexcept;
    static bool IsGameplayInputEnabled() noexcept;
    static bool IsMouseCaptured() noexcept;
    static void OnFocusChanged(bool focused) noexcept;

    static glm::vec2 GetMousePosition() noexcept;
    static float GetMouseX() noexcept { return GetMousePosition().x; }
    static float GetMouseY() noexcept { return GetMousePosition().y; }

    static void SetViewportMousePos(const glm::vec2& pos) noexcept;
    static glm::vec2 GetViewportMousePosition(float viewportWidth = 1920.0f, float viewportHeight = 1080.0f) noexcept;

    static bool IsMouseOverUI() noexcept;
    static void SetMouseOverUI(bool state) noexcept;

    static glm::vec2 GetMouseDelta() noexcept;
    static float GetMouseDeltaX() noexcept;
    static float GetMouseDeltaY() noexcept;

    static glm::vec2 GetMouseScrollDelta() noexcept;
    static float GetMouseScrollX() noexcept;
    static float GetMouseScrollY() noexcept;

private:
    static void ApplyMouseMode(MouseMode mode) noexcept;

    static glm::vec2 s_CurrentMousePosition;
    static glm::vec2 s_LastMousePosition;
    static glm::vec2 s_MouseDelta;
    static glm::vec2 s_AccumulatedMouseDelta;
    static glm::vec2 s_CurrentScrollDelta;
    static glm::vec2 s_AccumulatedScrollDelta;
    static glm::vec2 s_ViewportMousePos;
    static bool s_ViewportMousePosValid;
    static bool s_IsMouseOverUI;
    static std::vector<uint32_t> s_TypedCharacters;
    static bool s_FirstMouse;
    static bool s_MouseMovedThisFrame;
    static bool s_GameplayInputEnabled;
    static MouseMode s_RequestedMouseMode;
    static MouseMode s_ActiveMouseMode;
    static std::array<bool, MAX_KEYS> s_CurrentKeyState;
    static std::array<bool, MAX_KEYS> s_PreviousKeyState;
    static std::array<bool, MAX_MOUSE_BUTTONS> s_CurrentMouseButtonState;
    static std::array<bool, MAX_MOUSE_BUTTONS> s_PreviousMouseButtonState;
};

}
