#include "rvelapch.h"
#include "UIInteraction.h"
#include "UILayout.h"
#include "Scene/Scene.h"
#include "Scene/Entity.h"
#include "Scene/Components.h"
#include "Scene/Components/UIComponents.h"
#include "Script/ScriptSystem.h"
#include "Input/Input.h"
#include "Core/Log.h"
#include <algorithm>
#include <cmath>

namespace rv {

namespace {

template<typename Invoker>
bool FindAndInvokeScriptCallback(Scene* scene, entt::entity entity, const std::string& callbackName, Invoker&& invoker)
{
    if (callbackName.empty() || !scene)
        return false;

    auto tryInvoke = [&](entt::entity targetScriptEntity) -> bool {
        sol::table luaInst = scene->GetScriptSystem().GetScriptInstance(targetScriptEntity);
        if (!luaInst.valid())
            return false;

        sol::protected_function func = luaInst[callbackName];
        if (!func.valid())
            return false;

        sol::protected_function_result result = invoker(luaInst, func);
        if (!result.valid())
        {
            sol::error err = result;
            LOG_ERROR("Lua UI callback error [{}] on entity {}: {}", callbackName, static_cast<uint32_t>(entity), err.what());
        }
        return true;
    };

    if (scene->HasComponent<ScriptComponent>(entity) && tryInvoke(entity))
        return true;

    entt::entity parent = scene->GetParent(entity);
    while (parent != entt::null)
    {
        if (scene->HasComponent<ScriptComponent>(parent) && tryInvoke(parent))
            return true;
        parent = scene->GetParent(parent);
    }

    auto view = scene->GetRegistry().view<ScriptComponent>();
    for (auto scriptEntity : view)
    {
        if (scriptEntity != entity && tryInvoke(scriptEntity))
            return true;
    }

    return false;
}

bool IsEntityOrDescendant(Scene* scene, entt::entity ancestor, entt::entity candidate)
{
    entt::entity current = candidate;
    while (current != entt::null)
    {
        if (current == ancestor)
            return true;
        current = scene->GetParent(current);
    }
    return false;
}

entt::entity FindTopHitInSubtree(Scene* scene, entt::entity entity, const glm::vec2& uiMousePos)
{
    if (!scene->IsEntityActive(entity))
        return entt::null;

    const bool hasRect = scene->HasComponent<RectTransformComponent>(entity);
    bool clipChildren = false;
    if (scene->HasComponent<UIScrollRectComponent>(entity))
        clipChildren = true;
    else if (scene->HasComponent<UIPanelComponent>(entity))
        clipChildren = scene->GetComponent<UIPanelComponent>(entity).clipChildren;

    bool allowChildren = true;
    if (hasRect && clipChildren)
    {
        const auto& rect = scene->GetComponent<RectTransformComponent>(entity);
        allowChildren = UILayout::IsPointInRect(uiMousePos, rect.computedScreenRect, rect.computedRotation);
    }

    if (allowChildren && scene->HasComponent<SceneTreeComponent>(entity))
    {
        const auto& children = scene->GetComponent<SceneTreeComponent>(entity).children;
        if (scene->HasComponent<UITabContainerComponent>(entity))
        {
            const auto& tabs = scene->GetComponent<UITabContainerComponent>(entity);
            if (tabs.activeTabIndex >= 0 && tabs.activeTabIndex < static_cast<int>(children.size()))
            {
                if (entt::entity hit = FindTopHitInSubtree(scene, children[tabs.activeTabIndex], uiMousePos); hit != entt::null)
                    return hit;
            }
            else
            {
                for (auto it = children.rbegin(); it != children.rend(); ++it)
                {
                    if (entt::entity hit = FindTopHitInSubtree(scene, *it, uiMousePos); hit != entt::null)
                        return hit;
                }
            }
        }
        else
        {
            for (auto it = children.rbegin(); it != children.rend(); ++it)
            {
                if (entt::entity hit = FindTopHitInSubtree(scene, *it, uiMousePos); hit != entt::null)
                    return hit;
            }
        }
    }

    if (hasRect && UILayout::HasAnyUIComponent(scene, entity))
    {
        const auto& rect = scene->GetComponent<RectTransformComponent>(entity);
        if (rect.raycastTarget && UILayout::IsPointInRect(uiMousePos, rect.computedScreenRect, rect.computedRotation))
            return entity;
    }

    return entt::null;
}

entt::entity FindTopHitEntity(Scene* scene, const glm::vec2& uiMousePos)
{
    const std::vector<UICanvasEntry> canvases = UILayout::CollectSortedCanvases(scene);
    if (canvases.empty())
    {
        auto rectView = scene->GetRegistry().view<RectTransformComponent>();
        for (auto it = rectView.rbegin(); it != rectView.rend(); ++it)
        {
            entt::entity entity = *it;
            entt::entity parent = scene->GetParent(entity);
            if (parent == entt::null || !scene->HasComponent<RectTransformComponent>(parent))
            {
                if (entt::entity hit = FindTopHitInSubtree(scene, entity, uiMousePos); hit != entt::null)
                    return hit;
            }
        }
        return entt::null;
    }

    for (auto it = canvases.rbegin(); it != canvases.rend(); ++it)
    {
        const auto& canvas = scene->GetComponent<UICanvasComponent>(it->entity);
        if (canvas.mode == CanvasMode::WorldSpace)
            continue;

        if (entt::entity hit = FindTopHitInSubtree(scene, it->entity, uiMousePos); hit != entt::null)
            return hit;
    }

    return entt::null;
}

void ResetInteractionStates(Scene* scene)
{
    for (auto entity : scene->GetRegistry().view<UIButtonComponent>())
    {
        auto& button = scene->GetComponent<UIButtonComponent>(entity);
        button.isHovered = false;
        button.isPressed = false;
    }

    for (auto entity : scene->GetRegistry().view<UISliderComponent>())
        scene->GetComponent<UISliderComponent>(entity).isDragging = false;

    for (auto entity : scene->GetRegistry().view<UIPanelComponent>())
        scene->GetComponent<UIPanelComponent>(entity).isDragging = false;

    for (auto entity : scene->GetRegistry().view<UIScrollRectComponent>())
    {
        auto& scroll = scene->GetComponent<UIScrollRectComponent>(entity);
        scroll.isDraggingVertical = false;
        scroll.isDraggingHorizontal = false;
        scroll.isThumbHovered = false;
    }

    for (auto entity : scene->GetRegistry().view<UITextInputComponent>())
        scene->GetComponent<UITextInputComponent>(entity).isHovered = false;

    for (auto entity : scene->GetRegistry().view<UICheckboxComponent>())
        scene->GetComponent<UICheckboxComponent>(entity).isHovered = false;

    for (auto entity : scene->GetRegistry().view<UITabContainerComponent>())
        scene->GetComponent<UITabContainerComponent>(entity).hoveredTabIndex = -1;
}

void UpdateButtons(Scene* scene, entt::entity hitEntity, bool mousePressed, bool mouseHeld, bool mouseReleased)
{
    auto view = scene->GetRegistry().view<RectTransformComponent, UIButtonComponent>();
    for (auto entity : view)
    {
        auto& button = view.get<UIButtonComponent>(entity);
        if (!scene->IsEntityActive(entity) || !button.interactable)
        {
            button.isHovered = false;
            button.isPressed = false;
            continue;
        }

        const bool hovered = (entity == hitEntity);
        button.isHovered = hovered;

        if (hovered && mousePressed)
        {
            button.isPressed = true;
            if (button.onClick) button.onClick();
            if (!button.luaCallback.empty())
                UIInteraction::DispatchLuaCallback(scene, entity, button.luaCallback);
        }
        else if (mouseReleased || !mouseHeld)
        {
            button.isPressed = false;
        }
    }
}

void UpdateSliders(Scene* scene, entt::entity hitEntity, const glm::vec2& uiMousePos, bool mousePressed, bool mouseHeld, bool mouseReleased)
{
    auto view = scene->GetRegistry().view<RectTransformComponent, UISliderComponent>();
    for (auto entity : view)
    {
        auto& slider = view.get<UISliderComponent>(entity);
        if (!scene->IsEntityActive(entity) || !slider.interactable)
        {
            slider.isDragging = false;
            continue;
        }

        const auto& rect = view.get<RectTransformComponent>(entity);
        if (entity == hitEntity && mousePressed)
            slider.isDragging = true;

        if (mouseReleased || !mouseHeld)
            slider.isDragging = false;

        if (slider.isDragging && mouseHeld)
        {
            const glm::vec2 localPos = UILayout::ScreenToRectSpace(uiMousePos, rect.computedScreenRect, rect.computedRotation);
            const float width = rect.computedScreenRect.z - rect.computedScreenRect.x;
            if (width > 0.0f)
            {
                const float t = std::clamp((localPos.x - rect.computedScreenRect.x) / width, 0.0f, 1.0f);
                const float newValue = slider.minValue + t * (slider.maxValue - slider.minValue);
                if (newValue != slider.value)
                {
                    slider.value = newValue;
                    if (slider.onValueChanged) slider.onValueChanged(slider.value);
                    if (!slider.luaCallback.empty())
                        UIInteraction::DispatchLuaCallback(scene, entity, slider.luaCallback, slider.value);
                }
            }
        }
    }
}

void UpdateCheckboxes(Scene* scene, entt::entity hitEntity, bool mousePressed)
{
    auto view = scene->GetRegistry().view<RectTransformComponent, UICheckboxComponent>();
    for (auto entity : view)
    {
        auto& cb = view.get<UICheckboxComponent>(entity);
        if (!scene->IsEntityActive(entity) || !cb.interactable)
        {
            cb.isHovered = false;
            continue;
        }

        const bool hovered = (entity == hitEntity);
        cb.isHovered = hovered;

        if (hovered && mousePressed)
        {
            cb.isChecked = !cb.isChecked;
            if (cb.onValueChanged) cb.onValueChanged(cb.isChecked);
            if (!cb.luaCallback.empty())
                UIInteraction::DispatchLuaCallback(scene, entity, cb.luaCallback, cb.isChecked ? 1.0f : 0.0f);
        }
    }
}

void UpdateDraggablePanels(Scene* scene, entt::entity hitEntity, const glm::vec2& uiMousePos, bool mousePressed, bool mouseHeld, bool mouseReleased)
{
    auto view = scene->GetRegistry().view<RectTransformComponent, UIPanelComponent>();
    for (auto entity : view)
    {
        auto& panel = view.get<UIPanelComponent>(entity);
        if (!scene->IsEntityActive(entity) || !panel.isDraggable)
        {
            panel.isDragging = false;
            continue;
        }

        auto& rect = view.get<RectTransformComponent>(entity);
        const glm::vec4 headerRect = glm::vec4(
            rect.computedScreenRect.x,
            rect.computedScreenRect.w - panel.headerHeight,
            rect.computedScreenRect.z,
            rect.computedScreenRect.w
        );

        if (entity == hitEntity && mousePressed && UILayout::IsPointInRect(uiMousePos, headerRect, rect.computedRotation))
        {
            panel.isDragging = true;
            panel.dragOffset = glm::vec2(uiMousePos.x - rect.position.x, uiMousePos.y - rect.position.y);
        }

        if (mouseReleased || !mouseHeld)
            panel.isDragging = false;

        if (panel.isDragging && mouseHeld)
            rect.position = glm::vec2(uiMousePos.x - panel.dragOffset.x, uiMousePos.y - panel.dragOffset.y);
    }
}

void HandleFocusedTextInput(Scene* scene, entt::entity entity, UITextInputComponent& input, float dt,
    const std::vector<uint32_t>& typedChars, bool backspacePressed, bool deletePressed, bool leftPressed, bool rightPressed, bool enterPressed)
{
    input.cursorBlinkTimer += dt;
    if (input.cursorBlinkTimer >= 0.5f)
    {
        input.cursorBlinkTimer = 0.0f;
        input.cursorVisible = !input.cursorVisible;
    }

    auto resetBlink = [&]() {
        input.cursorVisible = true;
        input.cursorBlinkTimer = 0.0f;
    };

    bool textChanged = false;

    for (uint32_t cp : typedChars)
    {
        if (cp >= 32 && cp <= 126 && input.text.length() < input.maxLength)
        {
            input.cursorPosition = std::clamp(input.cursorPosition, 0, static_cast<int>(input.text.length()));
            input.text.insert(input.text.begin() + input.cursorPosition, static_cast<char>(cp));
            input.cursorPosition++;
            resetBlink();
            textChanged = true;
        }
    }

    if (backspacePressed && input.cursorPosition > 0 && !input.text.empty())
    {
        input.cursorPosition = std::clamp(input.cursorPosition, 0, static_cast<int>(input.text.length()));
        input.text.erase(input.cursorPosition - 1, 1);
        input.cursorPosition--;
        resetBlink();
        textChanged = true;
    }

    if (deletePressed && input.cursorPosition < static_cast<int>(input.text.length()))
    {
        input.text.erase(input.cursorPosition, 1);
        resetBlink();
        textChanged = true;
    }

    if (leftPressed && input.cursorPosition > 0)
    {
        input.cursorPosition--;
        resetBlink();
    }

    if (rightPressed && input.cursorPosition < static_cast<int>(input.text.length()))
    {
        input.cursorPosition++;
        resetBlink();
    }

    if (textChanged)
    {
        if (input.onValueChanged) input.onValueChanged(input.text);
        if (!input.luaCallback.empty())
            UIInteraction::DispatchLuaCallbackString(scene, entity, input.luaCallback, input.text);
    }

    if (enterPressed)
    {
        if (input.onSubmit) input.onSubmit(input.text);
        if (!input.luaSubmitCallback.empty())
            UIInteraction::DispatchLuaCallbackString(scene, entity, input.luaSubmitCallback, input.text);
    }
}

void UpdateTextInputs(Scene* scene, entt::entity hitEntity, float dt, bool mousePressed)
{
    const auto& typedChars = Input::GetTypedCharacters();
    const bool backspacePressed = Input::IsKeyJustPressed(KeyCode::Backspace);
    const bool deletePressed = Input::IsKeyJustPressed(KeyCode::Delete);
    const bool leftPressed = Input::IsKeyJustPressed(KeyCode::Left);
    const bool rightPressed = Input::IsKeyJustPressed(KeyCode::Right);
    const bool enterPressed = Input::IsKeyJustPressed(KeyCode::Enter);

    auto view = scene->GetRegistry().view<RectTransformComponent, UITextInputComponent>();
    for (auto entity : view)
    {
        auto& input = view.get<UITextInputComponent>(entity);
        if (!scene->IsEntityActive(entity) || !input.interactable)
        {
            input.isFocused = false;
            input.isHovered = false;
            continue;
        }

        const bool hovered = (entity == hitEntity);
        input.isHovered = hovered;

        if (mousePressed)
        {
            if (hovered)
            {
                input.isFocused = true;
                input.cursorPosition = static_cast<int>(input.text.length());
                input.cursorBlinkTimer = 0.0f;
                input.cursorVisible = true;
            }
            else
            {
                input.isFocused = false;
            }
        }

        if (input.isFocused)
        {
            HandleFocusedTextInput(scene, entity, input, dt, typedChars, backspacePressed, deletePressed, leftPressed, rightPressed, enterPressed);
        }
    }
}

void UpdateScrollRects(Scene* scene, entt::entity hitEntity, const glm::vec2& uiMousePos, bool mousePressed, bool mouseHeld, bool mouseReleased)
{
    const float mouseScroll = Input::GetMouseScrollY();
    auto view = scene->GetRegistry().view<RectTransformComponent, UIScrollRectComponent>();

    for (auto entity : view)
    {
        auto& scroll = view.get<UIScrollRectComponent>(entity);
        if (!scene->IsEntityActive(entity))
        {
            scroll.isDraggingVertical = false;
            scroll.isThumbHovered = false;
            continue;
        }

        const auto& rect = view.get<RectTransformComponent>(entity);
        const float viewH = rect.computedScreenRect.w - rect.computedScreenRect.y;

        glm::vec4 trackRect(0.0f);
        glm::vec4 thumbRect(0.0f);
        const bool hasScrollbar = UILayout::ComputeVerticalScrollbarRects(rect.computedScreenRect, scroll, trackRect, thumbRect);

        scroll.isThumbHovered = (entity == hitEntity) && hasScrollbar && UILayout::IsPointInRect(uiMousePos, thumbRect, rect.computedRotation);

        const bool hoveredOrChild = (hitEntity != entt::null) && IsEntityOrDescendant(scene, entity, hitEntity);
        if (hoveredOrChild && scroll.vertical && std::abs(mouseScroll) > 0.001f)
        {
            const float maxScrollY = std::max(1.0f, scroll.contentSize.y - viewH);
            scroll.scrollPosition.y = std::clamp(scroll.scrollPosition.y - (mouseScroll * scroll.scrollSpeed) / maxScrollY, 0.0f, 1.0f);
            if (scroll.onScroll) scroll.onScroll(scroll.scrollPosition);
            if (!scroll.luaCallback.empty())
                UIInteraction::DispatchLuaCallback(scene, entity, scroll.luaCallback, scroll.scrollPosition.y);
        }

        if (scroll.isThumbHovered && mousePressed)
        {
            scroll.isDraggingVertical = true;
            scroll.dragStartMouseY = uiMousePos.y;
            scroll.dragStartScrollY = scroll.scrollPosition.y;
        }

        if (mouseReleased || !mouseHeld)
            scroll.isDraggingVertical = false;

        if (scroll.isDraggingVertical && mouseHeld)
        {
            const float thumbH = std::max(20.0f, viewH * (viewH / scroll.contentSize.y));
            const float maxTravel = viewH - thumbH;
            if (maxTravel > 0.0f)
            {
                const float deltaY = uiMousePos.y - scroll.dragStartMouseY;
                scroll.scrollPosition.y = std::clamp(scroll.dragStartScrollY - (deltaY / maxTravel), 0.0f, 1.0f);
                if (scroll.onScroll) scroll.onScroll(scroll.scrollPosition);
                if (!scroll.luaCallback.empty())
                    UIInteraction::DispatchLuaCallback(scene, entity, scroll.luaCallback, scroll.scrollPosition.y);
            }
        }
    }
}

void UpdateTabContainers(Scene* scene, entt::entity hitEntity, const glm::vec2& uiMousePos, bool mousePressed)
{
    auto view = scene->GetRegistry().view<RectTransformComponent, UITabContainerComponent>();
    for (auto entity : view)
    {
        auto& tabs = view.get<UITabContainerComponent>(entity);
        tabs.hoveredTabIndex = -1;

        if (!scene->IsEntityActive(entity) || entity != hitEntity)
            continue;

        const auto& rect = view.get<RectTransformComponent>(entity);
        const float viewW = rect.computedScreenRect.z - rect.computedScreenRect.x;
        const int numTabs = static_cast<int>(tabs.tabTitles.size());
        if (numTabs <= 0)
            continue;

        const float tabW = (viewW - (tabs.tabSpacing * (numTabs - 1))) / static_cast<float>(numTabs);
        const float tabTop = rect.computedScreenRect.w;
        const float tabBottom = tabTop - tabs.tabHeight;

        for (int i = 0; i < numTabs; i++)
        {
            const float tabLeft = rect.computedScreenRect.x + i * (tabW + tabs.tabSpacing);
            const glm::vec4 tabRect = glm::vec4(tabLeft, tabBottom, tabLeft + tabW, tabTop);
            if (UILayout::IsPointInRect(uiMousePos, tabRect, rect.computedRotation))
            {
                tabs.hoveredTabIndex = i;
                if (mousePressed && tabs.activeTabIndex != i)
                {
                    tabs.activeTabIndex = i;
                    if (tabs.onTabChanged) tabs.onTabChanged(i);
                    if (!tabs.luaCallback.empty())
                        UIInteraction::DispatchLuaCallback(scene, entity, tabs.luaCallback, static_cast<float>(i));
                }
                break;
            }
        }
    }
}

} // namespace

void UIInteraction::UpdateInteractions(Scene* scene, float dt, const glm::vec2& viewportSize, const glm::vec2& mousePos, bool mousePressed, bool mouseHeld, bool mouseReleased)
{
    if (!scene) return;

    if (Input::IsMouseCaptured())
    {
        ResetInteractionStates(scene);
        Input::SetMouseOverUI(false);
        return;
    }

    const glm::vec2 uiMousePos = { mousePos.x, viewportSize.y - mousePos.y };
    const entt::entity hitEntity = FindTopHitEntity(scene, uiMousePos);

    UpdateButtons(scene, hitEntity, mousePressed, mouseHeld, mouseReleased);
    UpdateSliders(scene, hitEntity, uiMousePos, mousePressed, mouseHeld, mouseReleased);
    UpdateCheckboxes(scene, hitEntity, mousePressed);
    UpdateDraggablePanels(scene, hitEntity, uiMousePos, mousePressed, mouseHeld, mouseReleased);
    UpdateTextInputs(scene, hitEntity, dt, mousePressed);
    UpdateScrollRects(scene, hitEntity, uiMousePos, mousePressed, mouseHeld, mouseReleased);
    UpdateTabContainers(scene, hitEntity, uiMousePos, mousePressed);

    Input::SetMouseOverUI(hitEntity != entt::null);
}

void UIInteraction::DispatchLuaCallbackString(Scene* scene, entt::entity entity, const std::string& callbackName, const std::string& param)
{
    const bool invoked = FindAndInvokeScriptCallback(scene, entity, callbackName, [&](sol::table& luaInst, sol::protected_function& func) {
        return func(luaInst, param, Entity(entity, scene));
    });

    if (!invoked && !callbackName.empty() && scene)
        LOG_WARN("UI Callback '{}' was triggered on entity {}, but no script function was found!", callbackName, static_cast<uint32_t>(entity));
}

void UIInteraction::DispatchLuaCallback(Scene* scene, entt::entity entity, const std::string& callbackName, float param)
{
    if (callbackName.empty() || !scene) return;

    const bool isSlider = scene->HasComponent<UISliderComponent>(entity);
    const bool isCheckbox = scene->HasComponent<UICheckboxComponent>(entity);

    const bool invoked = FindAndInvokeScriptCallback(scene, entity, callbackName, [&](sol::table& luaInst, sol::protected_function& func) {
        if (isSlider)
            return func(luaInst, param, Entity(entity, scene));
        if (isCheckbox)
            return func(luaInst, param > 0.5f, Entity(entity, scene));
        return func(luaInst, Entity(entity, scene));
    });

    if (!invoked)
        LOG_WARN("UI Callback '{}' was triggered on entity {}, but no script function was found!", callbackName, static_cast<uint32_t>(entity));
}

}
