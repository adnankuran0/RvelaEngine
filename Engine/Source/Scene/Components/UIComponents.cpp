#include "rvelapch.h"
#include "UIComponents.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"

namespace rv {

namespace {

inline json WriteVec2(const glm::vec2& v)
{
    return { v.x, v.y };
}

inline json WriteVec4(const glm::vec4& v)
{
    return { v.x, v.y, v.z, v.w };
}

inline void ReadVec2(const json& j, const char* key, glm::vec2& out)
{
    if (j.contains(key))
    {
        out.x = j[key][0];
        out.y = j[key][1];
    }
}

inline void ReadVec4(const json& j, const char* key, glm::vec4& out)
{
    if (j.contains(key))
    {
        out.x = j[key][0];
        out.y = j[key][1];
        out.z = j[key][2];
        out.w = j[key][3];
    }
}

template<typename T>
inline void ReadValue(const json& j, const char* key, T& out)
{
    if (j.contains(key))
        out = j[key].get<T>();
}

template<typename EnumT>
inline void ReadEnum(const json& j, const char* key, EnumT& out)
{
    if (j.contains(key))
        out = static_cast<EnumT>(j[key].get<int>());
}

inline void ReadUUID(const json& j, const char* key, AssetUUID& out)
{
    if (j.contains(key))
        out = AssetUUID::FromString(j[key].get<std::string>());
}

} // namespace

glm::vec4 RectTransformComponent::CalculateScreenRect(const glm::vec2& parentPos, const glm::vec2& parentSize) const
{
    float anchorLeft = parentPos.x + anchorMin.x * parentSize.x;
    float anchorRight = parentPos.x + anchorMax.x * parentSize.x;
    float anchorBottom = parentPos.y + anchorMin.y * parentSize.y;
    float anchorTop = parentPos.y + anchorMax.y * parentSize.y;

    float width = (anchorMin.x == anchorMax.x) ? size.x * scale.x : (anchorRight - anchorLeft) + size.x * scale.x;
    float height = (anchorMin.y == anchorMax.y) ? size.y * scale.y : (anchorTop - anchorBottom) + size.y * scale.y;

    float pivotX = anchorLeft + position.x - (pivot.x * width);
    float pivotY = anchorBottom + position.y - (pivot.y * height);

    return glm::vec4(pivotX, pivotY, pivotX + width, pivotY + height);
}

json UICanvasComponent::Serialize() const
{
    json j;
    j["mode"] = static_cast<int>(mode);
    j["referenceResolution"] = WriteVec2(referenceResolution);
    j["matchWidthOrHeight"] = matchWidthOrHeight;
    j["sortOrder"] = sortOrder;
    j["depthTest"] = depthTest;
    j["billboardMode"] = static_cast<int>(billboardMode);
    j["constantScreenSize"] = constantScreenSize;
    j["constantScaleFactor"] = constantScaleFactor;
    return j;
}

void UICanvasComponent::Deserialize(const json& j)
{
    ReadEnum(j, "mode", mode);
    ReadVec2(j, "referenceResolution", referenceResolution);
    ReadValue(j, "matchWidthOrHeight", matchWidthOrHeight);
    ReadValue(j, "sortOrder", sortOrder);
    ReadValue(j, "depthTest", depthTest);
    ReadEnum(j, "billboardMode", billboardMode);
    ReadValue(j, "constantScreenSize", constantScreenSize);
    ReadValue(j, "constantScaleFactor", constantScaleFactor);
}

json RectTransformComponent::Serialize() const
{
    json j;
    j["position"] = WriteVec2(position);
    j["size"] = WriteVec2(size);
    j["anchorMin"] = WriteVec2(anchorMin);
    j["anchorMax"] = WriteVec2(anchorMax);
    j["pivot"] = WriteVec2(pivot);
    j["rotation"] = rotation;
    j["scale"] = WriteVec2(scale);
    j["raycastTarget"] = raycastTarget;
    return j;
}

void RectTransformComponent::Deserialize(const json& j)
{
    ReadVec2(j, "position", position);
    ReadVec2(j, "size", size);
    ReadVec2(j, "anchorMin", anchorMin);
    ReadVec2(j, "anchorMax", anchorMax);
    ReadVec2(j, "pivot", pivot);
    ReadValue(j, "rotation", rotation);
    ReadVec2(j, "scale", scale);
    ReadValue(j, "raycastTarget", raycastTarget);
}

json UIImageComponent::Serialize() const
{
    json j;
    j["color"] = WriteVec4(color);
    j["textureUUID"] = textureUUID.ToString();
    j["imageType"] = static_cast<int>(imageType);
    j["cornerRadius"] = cornerRadius;
    return j;
}

void UIImageComponent::Deserialize(const json& j)
{
    ReadVec4(j, "color", color);
    if (j.contains("textureUUID")) {
        textureUUID = AssetUUID::FromString(j["textureUUID"].get<std::string>());
    } else if (j.contains("texturePath")) {
        std::string tp = j["texturePath"].get<std::string>();
        if (!tp.empty()) textureUUID = AssetManager::Get().GetRegistry().GetUUID(tp);
    }
    ReadEnum(j, "imageType", imageType);
    ReadValue(j, "cornerRadius", cornerRadius);
}

json UITextComponent::Serialize() const
{
    json j;
    j["text"] = text;
    j["color"] = WriteVec4(color);
    j["fontSize"] = fontSize;
    j["alignment"] = static_cast<int>(alignment);
    j["verticalAlignment"] = static_cast<int>(verticalAlignment);
    j["fontPath"] = fontPath;
    j["fontUUID"] = fontUUID.ToString();
    j["isBold"] = isBold;
    j["isOutline"] = isOutline;
    j["outlineSize"] = outlineSize;
    j["outlineColor"] = WriteVec4(outlineColor);
    j["wordWrap"] = wordWrap;
    j["lineSpacing"] = lineSpacing;
    j["characterSpacing"] = characterSpacing;
    return j;
}

void UITextComponent::Deserialize(const json& j)
{
    ReadValue(j, "text", text);
    ReadVec4(j, "color", color);
    ReadValue(j, "fontSize", fontSize);
    ReadEnum(j, "alignment", alignment);
    ReadEnum(j, "verticalAlignment", verticalAlignment);
    ReadValue(j, "fontPath", fontPath);
    ReadUUID(j, "fontUUID", fontUUID);
    ReadValue(j, "isBold", isBold);
    ReadValue(j, "isOutline", isOutline);
    ReadValue(j, "outlineSize", outlineSize);
    ReadVec4(j, "outlineColor", outlineColor);
    ReadValue(j, "wordWrap", wordWrap);
    ReadValue(j, "lineSpacing", lineSpacing);
    ReadValue(j, "characterSpacing", characterSpacing);
}

json UIButtonComponent::Serialize() const
{
    json j;
    j["normalColor"] = WriteVec4(normalColor);
    j["hoverColor"] = WriteVec4(hoverColor);
    j["pressedColor"] = WriteVec4(pressedColor);
    j["disabledColor"] = WriteVec4(disabledColor);
    j["cornerRadius"] = cornerRadius;
    j["interactable"] = interactable;

    j["normalTextureUUID"] = normalTextureUUID.ToString();
    j["hoverTextureUUID"] = hoverTextureUUID.ToString();
    j["pressedTextureUUID"] = pressedTextureUUID.ToString();
    j["disabledTextureUUID"] = disabledTextureUUID.ToString();
    j["imageType"] = static_cast<int>(imageType);
    j["borderSize"] = borderSize;

    j["text"] = text;
    j["textColor"] = WriteVec4(textColor);
    j["fontSize"] = fontSize;
    j["fontPath"] = fontPath;
    j["isBold"] = isBold;
    j["isOutline"] = isOutline;
    j["outlineSize"] = outlineSize;
    j["outlineColor"] = WriteVec4(outlineColor);
    j["luaCallback"] = luaCallback;
    return j;
}

void UIButtonComponent::Deserialize(const json& j)
{
    ReadVec4(j, "normalColor", normalColor);
    ReadVec4(j, "hoverColor", hoverColor);
    ReadVec4(j, "pressedColor", pressedColor);
    ReadVec4(j, "disabledColor", disabledColor);
    ReadValue(j, "cornerRadius", cornerRadius);
    ReadValue(j, "interactable", interactable);

    ReadUUID(j, "normalTextureUUID", normalTextureUUID);
    ReadUUID(j, "hoverTextureUUID", hoverTextureUUID);
    ReadUUID(j, "pressedTextureUUID", pressedTextureUUID);
    ReadUUID(j, "disabledTextureUUID", disabledTextureUUID);
    ReadEnum(j, "imageType", imageType);
    ReadValue(j, "borderSize", borderSize);

    ReadValue(j, "text", text);
    ReadVec4(j, "textColor", textColor);
    ReadValue(j, "fontSize", fontSize);
    ReadValue(j, "fontPath", fontPath);
    ReadValue(j, "isBold", isBold);
    ReadValue(j, "isOutline", isOutline);
    ReadValue(j, "outlineSize", outlineSize);
    ReadVec4(j, "outlineColor", outlineColor);
    ReadValue(j, "luaCallback", luaCallback);
}

json UISliderComponent::Serialize() const
{
    json j;
    j["minValue"] = minValue;
    j["maxValue"] = maxValue;
    j["value"] = value;
    j["interactable"] = interactable;
    j["backgroundColor"] = WriteVec4(backgroundColor);
    j["fillColor"] = WriteVec4(fillColor);
    j["handleColor"] = WriteVec4(handleColor);
    j["luaCallback"] = luaCallback;
    return j;
}

void UISliderComponent::Deserialize(const json& j)
{
    ReadValue(j, "minValue", minValue);
    ReadValue(j, "maxValue", maxValue);
    ReadValue(j, "value", value);
    ReadValue(j, "interactable", interactable);
    ReadVec4(j, "backgroundColor", backgroundColor);
    ReadVec4(j, "fillColor", fillColor);
    ReadVec4(j, "handleColor", handleColor);
    ReadValue(j, "luaCallback", luaCallback);
}

json UIProgressBarComponent::Serialize() const
{
    json j;
    j["value"] = value;
    j["backgroundColor"] = WriteVec4(backgroundColor);
    j["fillColor"] = WriteVec4(fillColor);

    j["backgroundTextureUUID"] = backgroundTextureUUID.ToString();
    j["fillTextureUUID"] = fillTextureUUID.ToString();
    j["borderColor"] = WriteVec4(borderColor);
    j["borderThickness"] = borderThickness;
    j["cornerRadius"] = cornerRadius;
    j["direction"] = static_cast<int>(direction);

    j["showPercentageText"] = showPercentageText;
    j["percentageTextColor"] = WriteVec4(percentageTextColor);
    j["percentageFontSize"] = percentageFontSize;
    return j;
}

void UIProgressBarComponent::Deserialize(const json& j)
{
    ReadValue(j, "value", value);
    ReadVec4(j, "backgroundColor", backgroundColor);
    ReadVec4(j, "fillColor", fillColor);

    ReadUUID(j, "backgroundTextureUUID", backgroundTextureUUID);
    ReadUUID(j, "fillTextureUUID", fillTextureUUID);
    ReadVec4(j, "borderColor", borderColor);
    ReadValue(j, "borderThickness", borderThickness);
    ReadValue(j, "cornerRadius", cornerRadius);
    ReadEnum(j, "direction", direction);

    ReadValue(j, "showPercentageText", showPercentageText);
    ReadVec4(j, "percentageTextColor", percentageTextColor);
    ReadValue(j, "percentageFontSize", percentageFontSize);
}

json UICheckboxComponent::Serialize() const
{
    json j;
    j["isChecked"] = isChecked;
    j["interactable"] = interactable;
    j["label"] = label;
    j["fontSize"] = fontSize;
    j["boxSize"] = boxSize;
    j["boxColor"] = WriteVec4(boxColor);
    j["checkmarkColor"] = WriteVec4(checkmarkColor);
    j["textColor"] = WriteVec4(textColor);
    j["luaCallback"] = luaCallback;
    return j;
}

void UICheckboxComponent::Deserialize(const json& j)
{
    ReadValue(j, "isChecked", isChecked);
    ReadValue(j, "interactable", interactable);
    ReadValue(j, "label", label);
    ReadValue(j, "fontSize", fontSize);
    ReadValue(j, "boxSize", boxSize);
    ReadVec4(j, "boxColor", boxColor);
    ReadVec4(j, "checkmarkColor", checkmarkColor);
    ReadVec4(j, "textColor", textColor);
    ReadValue(j, "luaCallback", luaCallback);
}

json UIPanelComponent::Serialize() const
{
    json j;
    j["backgroundColor"] = WriteVec4(backgroundColor);
    j["borderColor"] = WriteVec4(borderColor);
    j["borderThickness"] = borderThickness;
    j["cornerRadius"] = cornerRadius;
    j["backgroundTextureUUID"] = backgroundTextureUUID.ToString();
    j["imageType"] = static_cast<int>(imageType);
    j["clipChildren"] = clipChildren;

    j["isDraggable"] = isDraggable;
    j["headerHeight"] = headerHeight;
    j["title"] = title;
    j["headerColor"] = WriteVec4(headerColor);
    j["titleColor"] = WriteVec4(titleColor);
    j["titleFontSize"] = titleFontSize;
    return j;
}

void UIPanelComponent::Deserialize(const json& j)
{
    ReadVec4(j, "backgroundColor", backgroundColor);
    ReadVec4(j, "borderColor", borderColor);
    ReadValue(j, "borderThickness", borderThickness);
    ReadValue(j, "cornerRadius", cornerRadius);
    ReadUUID(j, "backgroundTextureUUID", backgroundTextureUUID);
    ReadEnum(j, "imageType", imageType);
    ReadValue(j, "clipChildren", clipChildren);

    ReadValue(j, "isDraggable", isDraggable);
    ReadValue(j, "headerHeight", headerHeight);
    ReadValue(j, "title", title);
    ReadVec4(j, "headerColor", headerColor);
    ReadVec4(j, "titleColor", titleColor);
    ReadValue(j, "titleFontSize", titleFontSize);
}

json UILayoutGroupComponent::Serialize() const
{
    json j;
    j["type"] = static_cast<int>(type);
    j["spacing"] = spacing;
    j["padding"] = WriteVec4(padding);
    j["alignment"] = static_cast<int>(alignment);
    j["fitChildren"] = fitChildren;
    j["controlChildWidth"] = controlChildWidth;
    j["controlChildHeight"] = controlChildHeight;
    return j;
}

void UILayoutGroupComponent::Deserialize(const json& j)
{
    ReadEnum(j, "type", type);
    ReadValue(j, "spacing", spacing);
    ReadVec4(j, "padding", padding);
    ReadEnum(j, "alignment", alignment);
    ReadValue(j, "fitChildren", fitChildren);
    ReadValue(j, "controlChildWidth", controlChildWidth);
    ReadValue(j, "controlChildHeight", controlChildHeight);
}

json UITextInputComponent::Serialize() const
{
    json j;
    j["text"] = text;
    j["placeholder"] = placeholder;
    j["maxLength"] = maxLength;
    j["isPassword"] = isPassword;
    j["interactable"] = interactable;

    j["backgroundColor"] = WriteVec4(backgroundColor);
    j["borderColor"] = WriteVec4(borderColor);
    j["focusedBorderColor"] = WriteVec4(focusedBorderColor);
    j["borderThickness"] = borderThickness;
    j["cornerRadius"] = cornerRadius;

    j["textColor"] = WriteVec4(textColor);
    j["placeholderColor"] = WriteVec4(placeholderColor);
    j["cursorColor"] = WriteVec4(cursorColor);
    j["fontSize"] = fontSize;
    j["textPadding"] = WriteVec2(textPadding);

    j["luaCallback"] = luaCallback;
    j["luaSubmitCallback"] = luaSubmitCallback;
    return j;
}

void UITextInputComponent::Deserialize(const json& j)
{
    ReadValue(j, "text", text);
    ReadValue(j, "placeholder", placeholder);
    ReadValue(j, "maxLength", maxLength);
    ReadValue(j, "isPassword", isPassword);
    ReadValue(j, "interactable", interactable);

    ReadVec4(j, "backgroundColor", backgroundColor);
    ReadVec4(j, "borderColor", borderColor);
    ReadVec4(j, "focusedBorderColor", focusedBorderColor);
    ReadValue(j, "borderThickness", borderThickness);
    ReadValue(j, "cornerRadius", cornerRadius);

    ReadVec4(j, "textColor", textColor);
    ReadVec4(j, "placeholderColor", placeholderColor);
    ReadVec4(j, "cursorColor", cursorColor);
    ReadValue(j, "fontSize", fontSize);
    ReadVec2(j, "textPadding", textPadding);

    ReadValue(j, "luaCallback", luaCallback);
    ReadValue(j, "luaSubmitCallback", luaSubmitCallback);
}

json UIScrollRectComponent::Serialize() const
{
    json j;
    j["horizontal"] = horizontal;
    j["vertical"] = vertical;
    j["scrollPosition"] = WriteVec2(scrollPosition);
    j["contentSize"] = WriteVec2(contentSize);
    j["scrollSpeed"] = scrollSpeed;

    j["showScrollbar"] = showScrollbar;
    j["scrollbarWidth"] = scrollbarWidth;
    j["trackColor"] = WriteVec4(trackColor);
    j["thumbColor"] = WriteVec4(thumbColor);
    j["thumbHoverColor"] = WriteVec4(thumbHoverColor);
    j["cornerRadius"] = cornerRadius;

    j["luaCallback"] = luaCallback;
    return j;
}

void UIScrollRectComponent::Deserialize(const json& j)
{
    ReadValue(j, "horizontal", horizontal);
    ReadValue(j, "vertical", vertical);
    ReadVec2(j, "scrollPosition", scrollPosition);
    ReadVec2(j, "contentSize", contentSize);
    ReadValue(j, "scrollSpeed", scrollSpeed);

    ReadValue(j, "showScrollbar", showScrollbar);
    ReadValue(j, "scrollbarWidth", scrollbarWidth);
    ReadVec4(j, "trackColor", trackColor);
    ReadVec4(j, "thumbColor", thumbColor);
    ReadVec4(j, "thumbHoverColor", thumbHoverColor);
    ReadValue(j, "cornerRadius", cornerRadius);

    ReadValue(j, "luaCallback", luaCallback);
}

json UITabContainerComponent::Serialize() const
{
    json j;
    j["tabTitles"] = tabTitles;
    j["activeTabIndex"] = activeTabIndex;
    j["tabHeight"] = tabHeight;
    j["tabSpacing"] = tabSpacing;

    j["tabNormalColor"] = WriteVec4(tabNormalColor);
    j["tabHoverColor"] = WriteVec4(tabHoverColor);
    j["tabActiveColor"] = WriteVec4(tabActiveColor);
    j["tabTextColor"] = WriteVec4(tabTextColor);
    j["tabFontSize"] = tabFontSize;
    j["tabCornerRadius"] = tabCornerRadius;

    j["contentBackgroundColor"] = WriteVec4(contentBackgroundColor);
    j["contentCornerRadius"] = contentCornerRadius;

    j["luaCallback"] = luaCallback;
    return j;
}

void UITabContainerComponent::Deserialize(const json& j)
{
    ReadValue(j, "tabTitles", tabTitles);
    ReadValue(j, "activeTabIndex", activeTabIndex);
    ReadValue(j, "tabHeight", tabHeight);
    ReadValue(j, "tabSpacing", tabSpacing);

    ReadVec4(j, "tabNormalColor", tabNormalColor);
    ReadVec4(j, "tabHoverColor", tabHoverColor);
    ReadVec4(j, "tabActiveColor", tabActiveColor);
    ReadVec4(j, "tabTextColor", tabTextColor);
    ReadValue(j, "tabFontSize", tabFontSize);
    ReadValue(j, "tabCornerRadius", tabCornerRadius);

    ReadVec4(j, "contentBackgroundColor", contentBackgroundColor);
    ReadValue(j, "contentCornerRadius", contentCornerRadius);

    ReadValue(j, "luaCallback", luaCallback);
}

}
