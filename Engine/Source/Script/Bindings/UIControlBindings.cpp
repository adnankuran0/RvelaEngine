#include "rvelapch.h"
#include "sol/sol.hpp"
#include "UIBindings.h"
#include "Script/ComponentHandle.h"
#include "Scene/Components/UIComponents.h"

using namespace rv;

namespace {

template<typename CompT, typename FieldT>
auto BindProp(FieldT CompT::* member, FieldT fallback = FieldT{})
{
    return sol::property(
        [member, fallback](ComponentHandle<CompT>& h) -> FieldT {
            return h.Get() ? h.Get()->*member : fallback;
        },
        [member](ComponentHandle<CompT>& h, const FieldT& val) {
            if (auto* c = h.Get()) c->*member = val;
        }
    );
}

template<typename CompT, typename EnumT>
auto BindEnumProp(EnumT CompT::* member, int fallback = 0)
{
    return sol::property(
        [member, fallback](ComponentHandle<CompT>& h) -> int {
            return h.Get() ? static_cast<int>(h.Get()->*member) : fallback;
        },
        [member](ComponentHandle<CompT>& h, int val) {
            if (auto* c = h.Get()) c->*member = static_cast<EnumT>(val);
        }
    );
}

template<typename CompT, typename... Args>
auto BindEvent(std::function<void(Args...)> CompT::* member, const char* errorLabel)
{
    return [member, errorLabel](ComponentHandle<CompT>& h, sol::protected_function func) {
        if (auto* c = h.Get())
        {
            c->*member = [func, errorLabel](Args... args) {
                if (func.valid())
                {
                    auto result = func(args...);
                    if (!result.valid())
                    {
                        sol::error err = result;
                        LOG_ERROR("Lua {} error: {}", errorLabel, err.what());
                    }
                }
            };
        }
    };
}

} // namespace

using UIProgressBarHandle = ComponentHandle<UIProgressBarComponent>;
using UICheckboxHandle = ComponentHandle<UICheckboxComponent>;
using UIPanelHandle = ComponentHandle<UIPanelComponent>;
using UILayoutGroupHandle = ComponentHandle<UILayoutGroupComponent>;
using UITextInputHandle = ComponentHandle<UITextInputComponent>;
using UIScrollRectHandle = ComponentHandle<UIScrollRectComponent>;
using UITabContainerHandle = ComponentHandle<UITabContainerComponent>;

void LuaBindings::RegisterUIControlBindings(sol::state& lua)
{
    lua.new_usertype<UIProgressBarHandle>("UIProgressBarComponent",
        "IsValid", &UIProgressBarHandle::IsValid,
        "value", BindProp(&UIProgressBarComponent::value, 0.0f),
        "backgroundColor", BindProp(&UIProgressBarComponent::backgroundColor, glm::vec4(1.0f)),
        "fillColor", BindProp(&UIProgressBarComponent::fillColor, glm::vec4(1.0f)),
        "backgroundTextureUUID", BindProp(&UIProgressBarComponent::backgroundTextureUUID, AssetUUID::Invalid()),
        "fillTextureUUID", BindProp(&UIProgressBarComponent::fillTextureUUID, AssetUUID::Invalid()),
        "showPercentageText", BindProp(&UIProgressBarComponent::showPercentageText, false),
        "direction", BindEnumProp(&UIProgressBarComponent::direction, 0)
    );

    lua.new_usertype<UICheckboxHandle>("UICheckboxComponent",
        "IsValid", &UICheckboxHandle::IsValid,
        "isChecked", BindProp(&UICheckboxComponent::isChecked, false),
        "interactable", BindProp(&UICheckboxComponent::interactable, true),
        "label", BindProp(&UICheckboxComponent::label, std::string()),
        "fontSize", BindProp(&UICheckboxComponent::fontSize, 18.0f),
        "OnValueChanged", BindEvent(&UICheckboxComponent::onValueChanged, "Checkbox OnValueChanged")
    );

    lua.new_usertype<UIPanelHandle>("UIPanelComponent",
        "IsValid", &UIPanelHandle::IsValid,
        "backgroundColor", BindProp(&UIPanelComponent::backgroundColor, glm::vec4(1.0f)),
        "borderColor", BindProp(&UIPanelComponent::borderColor, glm::vec4(1.0f)),
        "borderThickness", BindProp(&UIPanelComponent::borderThickness, 0.0f),
        "cornerRadius", BindProp(&UIPanelComponent::cornerRadius, 0.0f),
        "title", BindProp(&UIPanelComponent::title, std::string()),
        "isDraggable", BindProp(&UIPanelComponent::isDraggable, false),
        "clipChildren", BindProp(&UIPanelComponent::clipChildren, false)
    );

    lua.new_usertype<UILayoutGroupHandle>("UILayoutGroupComponent",
        "IsValid", &UILayoutGroupHandle::IsValid,
        "type", BindEnumProp(&UILayoutGroupComponent::type, 0),
        "spacing", BindProp(&UILayoutGroupComponent::spacing, 0.0f),
        "fitChildren", BindProp(&UILayoutGroupComponent::fitChildren, false),
        "controlChildWidth", BindProp(&UILayoutGroupComponent::controlChildWidth, false),
        "controlChildHeight", BindProp(&UILayoutGroupComponent::controlChildHeight, false)
    );

    lua.new_usertype<UITextInputHandle>("UITextInputComponent",
        "IsValid", &UITextInputHandle::IsValid,
        "text", BindProp(&UITextInputComponent::text, std::string()),
        "placeholder", BindProp(&UITextInputComponent::placeholder, std::string()),
        "isPassword", BindProp(&UITextInputComponent::isPassword, false),
        "interactable", BindProp(&UITextInputComponent::interactable, true),
        "isFocused", BindProp(&UITextInputComponent::isFocused, false),
        "OnValueChanged", BindEvent(&UITextInputComponent::onValueChanged, "TextInput OnValueChanged"),
        "OnSubmit", BindEvent(&UITextInputComponent::onSubmit, "TextInput OnSubmit")
    );

    lua.new_usertype<UIScrollRectHandle>("UIScrollRectComponent",
        "IsValid", &UIScrollRectHandle::IsValid,
        "horizontal", BindProp(&UIScrollRectComponent::horizontal, false),
        "vertical", BindProp(&UIScrollRectComponent::vertical, true),
        "scrollPosition", BindProp(&UIScrollRectComponent::scrollPosition, glm::vec2(0.0f)),
        "contentSize", BindProp(&UIScrollRectComponent::contentSize, glm::vec2(0.0f)),
        "scrollSpeed", BindProp(&UIScrollRectComponent::scrollSpeed, 30.0f),
        "showScrollbar", BindProp(&UIScrollRectComponent::showScrollbar, true),
        "OnScroll", BindEvent(&UIScrollRectComponent::onScroll, "ScrollRect OnScroll")
    );

    lua.new_usertype<UITabContainerHandle>("UITabContainerComponent",
        "IsValid", &UITabContainerHandle::IsValid,
        "activeTabIndex", BindProp(&UITabContainerComponent::activeTabIndex, 0),
        "tabHeight", BindProp(&UITabContainerComponent::tabHeight, 34.0f),
        "AddTab", [](UITabContainerHandle& h, const std::string& title) {
            if (auto* c = h.Get()) c->tabTitles.push_back(title);
        },
        "GetTabCount", [](UITabContainerHandle& h) -> int {
            return h.Get() ? static_cast<int>(h.Get()->tabTitles.size()) : 0;
        },
        "OnTabChanged", BindEvent(&UITabContainerComponent::onTabChanged, "TabContainer OnTabChanged")
    );

    lua.new_enum<TextAlignment>("TextAlignment", {
        { "Left", TextAlignment::Left },
        { "Center", TextAlignment::Center },
        { "Right", TextAlignment::Right }
    });

    lua.new_enum<TextVerticalAlignment>("TextVerticalAlignment", {
        { "Top", TextVerticalAlignment::Top },
        { "Middle", TextVerticalAlignment::Middle },
        { "Bottom", TextVerticalAlignment::Bottom }
    });

    lua.new_enum<UILayoutType>("UILayoutType", {
        { "Vertical", UILayoutType::Vertical },
        { "Horizontal", UILayoutType::Horizontal }
    });

    lua.new_enum<UIChildAlignment>("UIChildAlignment", {
        { "Start", UIChildAlignment::Start },
        { "Center", UIChildAlignment::Center },
        { "End", UIChildAlignment::End }
    });

    lua.new_enum<UIProgressBarDirection>("UIProgressBarDirection", {
        { "LeftToRight", UIProgressBarDirection::LeftToRight },
        { "RightToLeft", UIProgressBarDirection::RightToLeft },
        { "BottomToTop", UIProgressBarDirection::BottomToTop },
        { "TopToBottom", UIProgressBarDirection::TopToBottom }
    });
}
