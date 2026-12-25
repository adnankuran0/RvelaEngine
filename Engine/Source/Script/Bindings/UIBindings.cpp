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

using RectTransformHandle = ComponentHandle<RectTransformComponent>;
using UICanvasHandle = ComponentHandle<UICanvasComponent>;
using UIImageHandle = ComponentHandle<UIImageComponent>;
using UITextHandle = ComponentHandle<UITextComponent>;
using UIButtonHandle = ComponentHandle<UIButtonComponent>;
using UISliderHandle = ComponentHandle<UISliderComponent>;

void LuaBindings::RegisterUIComponents(sol::state& lua)
{
    lua.new_usertype<RectTransformHandle>("RectTransformComponent",
        "IsValid", &RectTransformHandle::IsValid,
        "position", BindProp(&RectTransformComponent::position, glm::vec2(0.0f)),
        "size", BindProp(&RectTransformComponent::size, glm::vec2(0.0f)),
        "anchorMin", BindProp(&RectTransformComponent::anchorMin, glm::vec2(0.0f)),
        "anchorMax", BindProp(&RectTransformComponent::anchorMax, glm::vec2(0.0f)),
        "pivot", BindProp(&RectTransformComponent::pivot, glm::vec2(0.0f)),
        "rotation", BindProp(&RectTransformComponent::rotation, 0.0f),
        "scale", BindProp(&RectTransformComponent::scale, glm::vec2(1.0f)),
        "raycastTarget", BindProp(&RectTransformComponent::raycastTarget, true)
    );

    lua.new_usertype<UICanvasHandle>("UICanvasComponent",
        "IsValid", &UICanvasHandle::IsValid,
        "sortOrder", BindProp(&UICanvasComponent::sortOrder, 0),
        "billboardMode", BindEnumProp(&UICanvasComponent::billboardMode, 0),
        "isBillboard", sol::property(
            [](UICanvasHandle& h) { return h.Get() ? h.Get()->billboardMode != BillboardMode::Disabled : false; },
            [](UICanvasHandle& h, bool b) { if (auto* c = h.Get()) c->billboardMode = b ? BillboardMode::Spherical : BillboardMode::Disabled; }
        ),
        "constantScreenSize", BindProp(&UICanvasComponent::constantScreenSize, false),
        "constantScaleFactor", BindProp(&UICanvasComponent::constantScaleFactor, 1.0f)
    );

    lua.new_usertype<UIImageHandle>("UIImageComponent",
        "IsValid", &UIImageHandle::IsValid,
        "color", BindProp(&UIImageComponent::color, glm::vec4(1.0f)),
        "textureUUID", BindProp(&UIImageComponent::textureUUID, AssetUUID::Invalid()),
        "SetTexture", [](UIImageHandle& h, const AssetUUID& u) {
            if (auto* c = h.Get()) c->SetTexture(u);
        },
        "ClearTexture", [](UIImageHandle& h) {
            if (auto* c = h.Get()) c->ClearTexture();
        }
    );

    lua.new_usertype<UITextHandle>("UITextComponent",
        "IsValid", &UITextHandle::IsValid,
        "text", BindProp(&UITextComponent::text, std::string()),
        "color", BindProp(&UITextComponent::color, glm::vec4(1.0f)),
        "fontSize", BindProp(&UITextComponent::fontSize, 18.0f),
        "alignment", BindEnumProp(&UITextComponent::alignment, 0),
        "verticalAlignment", BindEnumProp(&UITextComponent::verticalAlignment, 1),
        "isBold", BindProp(&UITextComponent::isBold, false),
        "isOutline", BindProp(&UITextComponent::isOutline, false),
        "outlineSize", BindProp(&UITextComponent::outlineSize, 1.0f),
        "outlineColor", BindProp(&UITextComponent::outlineColor, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)),
        "wordWrap", BindProp(&UITextComponent::wordWrap, false),
        "lineSpacing", BindProp(&UITextComponent::lineSpacing, 1.2f),
        "characterSpacing", BindProp(&UITextComponent::characterSpacing, 0.0f)
    );

    lua.new_usertype<UIButtonHandle>("UIButtonComponent",
        "IsValid", &UIButtonHandle::IsValid,
        "interactable", BindProp(&UIButtonComponent::interactable, false),
        "text", BindProp(&UIButtonComponent::text, std::string()),
        "textColor", BindProp(&UIButtonComponent::textColor, glm::vec4(1.0f)),
        "fontSize", BindProp(&UIButtonComponent::fontSize, 24.0f),
        "isBold", BindProp(&UIButtonComponent::isBold, false),
        "normalColor", BindProp(&UIButtonComponent::normalColor, glm::vec4(1.0f)),
        "hoverColor", BindProp(&UIButtonComponent::hoverColor, glm::vec4(1.0f)),
        "pressedColor", BindProp(&UIButtonComponent::pressedColor, glm::vec4(1.0f)),
        "disabledColor", BindProp(&UIButtonComponent::disabledColor, glm::vec4(1.0f)),
        "normalTextureUUID", BindProp(&UIButtonComponent::normalTextureUUID, AssetUUID::Invalid()),
        "hoverTextureUUID", BindProp(&UIButtonComponent::hoverTextureUUID, AssetUUID::Invalid()),
        "pressedTextureUUID", BindProp(&UIButtonComponent::pressedTextureUUID, AssetUUID::Invalid()),
        "disabledTextureUUID", BindProp(&UIButtonComponent::disabledTextureUUID, AssetUUID::Invalid()),
        "cornerRadius", BindProp(&UIButtonComponent::cornerRadius, 0.0f),
        "OnClick", BindEvent(&UIButtonComponent::onClick, "OnClick")
    );

    lua.new_usertype<UISliderHandle>("UISliderComponent",
        "IsValid", &UISliderHandle::IsValid,
        "value", BindProp(&UISliderComponent::value, 0.0f),
        "minValue", BindProp(&UISliderComponent::minValue, 0.0f),
        "maxValue", BindProp(&UISliderComponent::maxValue, 1.0f),
        "OnValueChanged", BindEvent(&UISliderComponent::onValueChanged, "OnValueChanged")
    );

    RegisterUIControlBindings(lua);
}
