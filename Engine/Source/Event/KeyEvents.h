#pragma once

#include "Event.h"
#include "Input/KeyCodes.h"

namespace rv {

class KeyEvent : public Event {
public:
    explicit KeyEvent(KeyCode keyCode) noexcept : m_KeyCode(keyCode) {}

    KeyCode GetKeyCode() const noexcept { return m_KeyCode; }

protected:
    KeyCode m_KeyCode;
};

class KeyPressedEvent : public KeyEvent {
public:
    explicit KeyPressedEvent(KeyCode keyCode) noexcept : KeyEvent(keyCode) {}

    EventType GetEventType() const noexcept override { return EventType::KeyPressed; }
    const char* GetName() const noexcept override { return EVENT_NAME; }
    static EventType GetStaticType() noexcept { return EventType::KeyPressed; }

private:
    static constexpr const char* EVENT_NAME = "KeyPressed";
};

class KeyReleasedEvent : public KeyEvent {
public:
    explicit KeyReleasedEvent(KeyCode keyCode) noexcept : KeyEvent(keyCode) {}

    EventType GetEventType() const noexcept override { return EventType::KeyReleased; }
    const char* GetName() const noexcept override { return EVENT_NAME; }
    static EventType GetStaticType() noexcept { return EventType::KeyReleased; }

private:
    static constexpr const char* EVENT_NAME = "KeyReleased";
};

}
