#pragma once

#include "Event.h"
#include "Input/MouseCodes.h"
#include <glm/glm.hpp>

namespace rv {

class MouseButtonEvent : public Event {
public:
    explicit MouseButtonEvent(MouseCode mouseCode) noexcept : m_MouseCode(mouseCode) {}

    MouseCode GetMouseCode() const noexcept { return m_MouseCode; }

protected:
    MouseCode m_MouseCode;
};

class MouseButtonPressedEvent : public MouseButtonEvent {
public:
    explicit MouseButtonPressedEvent(MouseCode mouseCode) noexcept : MouseButtonEvent(mouseCode) {}

    EventType GetEventType() const noexcept override { return EventType::MouseButtonPressed; }
    const char* GetName() const noexcept override { return EVENT_NAME; }
    static EventType GetStaticType() noexcept { return EventType::MouseButtonPressed; }

private:
    static constexpr const char* EVENT_NAME = "MouseButtonPressed";
};

class MouseButtonReleasedEvent : public MouseButtonEvent {
public:
    explicit MouseButtonReleasedEvent(MouseCode mouseCode) noexcept : MouseButtonEvent(mouseCode) {}

    EventType GetEventType() const noexcept override { return EventType::MouseButtonReleased; }
    const char* GetName() const noexcept override { return EVENT_NAME; }
    static EventType GetStaticType() noexcept { return EventType::MouseButtonReleased; }

private:
    static constexpr const char* EVENT_NAME = "MouseButtonReleased";
};

class MouseMovedEvent : public Event {
public:
    MouseMovedEvent(float x, float y) noexcept : m_X(x), m_Y(y) {}

    EventType GetEventType() const noexcept override { return EventType::MouseMoved; }
    const char* GetName() const noexcept override { return EVENT_NAME; }
    static EventType GetStaticType() noexcept { return EventType::MouseMoved; }

    float GetX() const noexcept { return m_X; }
    float GetY() const noexcept { return m_Y; }
    glm::vec2 GetPos() const noexcept { return glm::vec2(m_X, m_Y); }

private:
    float m_X, m_Y;
    static constexpr const char* EVENT_NAME = "MouseMoved";
};

class MouseScrolledEvent : public Event {
public:
    MouseScrolledEvent(float xOffset, float yOffset) noexcept : m_XOffset(xOffset), m_YOffset(yOffset) {}

    EventType GetEventType() const noexcept override { return EventType::MouseScrolled; }
    const char* GetName() const noexcept override { return EVENT_NAME; }
    static EventType GetStaticType() noexcept { return EventType::MouseScrolled; }

    float GetXOffset() const noexcept { return m_XOffset; }
    float GetYOffset() const noexcept { return m_YOffset; }

private:
    float m_XOffset, m_YOffset;
    static constexpr const char* EVENT_NAME = "MouseScrolled";
};

}
