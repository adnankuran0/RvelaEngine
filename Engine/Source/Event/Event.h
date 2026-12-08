#pragma once

#include "Events.h"

namespace rv {

class Event {
public:
    virtual ~Event() = default;

    bool Handled = false;

    virtual EventType GetEventType() const noexcept = 0;
    virtual const char* GetName() const noexcept = 0;
};

class EventDispatcher {
public:
    explicit EventDispatcher(Event& event) noexcept : m_Event(event) {}

    template<typename T, typename F>
    bool Dispatch(const F& func) {
        if (m_Event.GetEventType() == T::GetStaticType()) {
            m_Event.Handled |= func(static_cast<T&>(m_Event));
            return true;
        }
        return false;
    }

private:
    Event& m_Event;
};

}
