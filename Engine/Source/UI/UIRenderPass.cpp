#include "rvelapch.h"
#include "Renderer/GPUResourceManager.h"
#include "UIRenderPass.h"
#include "UIRenderer.h"
#include "UILayout.h"
#include "Scene/Scene.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/UIComponents.h"
#include "Asset/AssetManager.h"
#include "Renderer/Renderer.h"
#include "Renderer/Shader.h"
#include "Renderer/Camera.h"
#include "Core/Engine.h"
#include <glad/gl.h>
#include <algorithm>

namespace rv {

namespace {

class GLStateScope
{
public:
    GLStateScope()
    {
        m_DepthTest = glIsEnabled(GL_DEPTH_TEST);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &m_DepthMask);
        m_CullFace = glIsEnabled(GL_CULL_FACE);
        m_Blend = glIsEnabled(GL_BLEND);
    }

    ~GLStateScope()
    {
        if (m_DepthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        glDepthMask(m_DepthMask);
        if (m_CullFace) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
        if (m_Blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    }

    GLStateScope(const GLStateScope&) = delete;
    GLStateScope& operator=(const GLStateScope&) = delete;

private:
    GLboolean m_DepthTest = GL_FALSE;
    GLboolean m_DepthMask = GL_TRUE;
    GLboolean m_CullFace = GL_FALSE;
    GLboolean m_Blend = GL_FALSE;
};

uint32_t ResolveTextureID(const AssetUUID& uuid)
{
    if (!uuid.IsValid())
        return 0;

    auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(uuid);
    if (!texAsset)
        return 0;

    return Renderer::GetResourceManager().GetOrUploadTexture(texAsset).GetID();
}

void DrawRectBorder(const glm::vec4& screenRect, float rotation, const glm::vec2& rectCenter, float thickness, const glm::vec4& color)
{
    if (thickness <= 0.0f || color.a <= 0.0f)
        return;

    UIRenderer::DrawQuadRotated(glm::vec4(screenRect.x, screenRect.y, screenRect.x + thickness, screenRect.w), rotation, color, 0, 0.0f, rectCenter);
    UIRenderer::DrawQuadRotated(glm::vec4(screenRect.z - thickness, screenRect.y, screenRect.z, screenRect.w), rotation, color, 0, 0.0f, rectCenter);
    UIRenderer::DrawQuadRotated(glm::vec4(screenRect.x, screenRect.y, screenRect.z, screenRect.y + thickness), rotation, color, 0, 0.0f, rectCenter);
    UIRenderer::DrawQuadRotated(glm::vec4(screenRect.x, screenRect.w - thickness, screenRect.z, screenRect.w), rotation, color, 0, 0.0f, rectCenter);
}

void DrawButtonWidget(Scene* scene, entt::entity entity, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const auto& button = scene->GetComponent<UIButtonComponent>(entity);
    const glm::vec4& screenRect = rect.computedScreenRect;

    glm::vec4 currentColor = button.normalColor;
    if (!button.interactable) currentColor = button.disabledColor;
    else if (button.isPressed) currentColor = button.pressedColor;
    else if (button.isHovered) currentColor = button.hoverColor;

    AssetUUID targetUUID = AssetUUID::Invalid();
    if (button.normalTextureUUID.IsValid())
    {
        if (!button.interactable && button.disabledTextureUUID.IsValid()) targetUUID = button.disabledTextureUUID;
        else if (button.isPressed && button.pressedTextureUUID.IsValid()) targetUUID = button.pressedTextureUUID;
        else if (button.isHovered && button.hoverTextureUUID.IsValid()) targetUUID = button.hoverTextureUUID;
        else targetUUID = button.normalTextureUUID;
    }
    else if (scene->HasComponent<UIImageComponent>(entity))
    {
        targetUUID = scene->GetComponent<UIImageComponent>(entity).textureUUID;
    }

    const uint32_t texId = ResolveTextureID(targetUUID);
    if (button.imageType == ImageType::Sliced && texId != 0)
        UIRenderer::DrawNineSlice(screenRect, currentColor, button.borderSize, texId);
    else
        UIRenderer::DrawQuadRotated(screenRect, rect.computedRotation, currentColor, texId, button.cornerRadius);

    if (!button.text.empty())
    {
        const float maxW = screenRect.z - screenRect.x;
        UIRenderer::DrawTextString(button.text, rectCenter, button.fontSize, button.textColor, TextAlignment::Center, rect.computedRotation, rectCenter, nullptr, button.isBold, button.isOutline, button.outlineSize, button.outlineColor, maxW);
    }
}

void DrawImageWidget(const UIImageComponent& image, const RectTransformComponent& rect)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    const uint32_t texId = ResolveTextureID(image.textureUUID);

    if (image.imageType == ImageType::Sliced)
        UIRenderer::DrawNineSlice(screenRect, image.color, 8.0f, texId);
    else
        UIRenderer::DrawQuadRotated(screenRect, rect.computedRotation, image.color, texId, image.cornerRadius);
}

void DrawPanelWidget(const UIPanelComponent& panel, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    const uint32_t texId = ResolveTextureID(panel.backgroundTextureUUID);

    if (panel.imageType == ImageType::Sliced && texId != 0)
        UIRenderer::DrawNineSlice(screenRect, panel.backgroundColor, 8.0f, texId);
    else
        UIRenderer::DrawQuadRotated(screenRect, rect.computedRotation, panel.backgroundColor, texId, panel.cornerRadius);

    DrawRectBorder(screenRect, rect.computedRotation, rectCenter, panel.borderThickness, panel.borderColor);

    if (panel.isDraggable || !panel.title.empty())
    {
        const glm::vec4 headerRect = glm::vec4(screenRect.x, screenRect.w - panel.headerHeight, screenRect.z, screenRect.w);
        UIRenderer::DrawQuadRotated(headerRect, rect.computedRotation, panel.headerColor, 0, panel.cornerRadius, rectCenter);
        if (!panel.title.empty())
        {
            const glm::vec2 titlePos = { screenRect.x + 12.0f, screenRect.w - panel.headerHeight * 0.5f };
            UIRenderer::DrawTextString(panel.title, titlePos, panel.titleFontSize, panel.titleColor, TextAlignment::Left, rect.computedRotation, rectCenter, nullptr, true);
        }
    }
}

void DrawSliderWidget(const UISliderComponent& slider, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    UIRenderer::DrawQuadRotated(screenRect, rect.computedRotation, slider.backgroundColor, 0, 4.0f, rectCenter);

    const float width = screenRect.z - screenRect.x;
    const float range = slider.maxValue - slider.minValue;
    const float t = (range != 0.0f) ? std::clamp((slider.value - slider.minValue) / range, 0.0f, 1.0f) : 0.0f;

    const glm::vec4 fillRect = glm::vec4(screenRect.x, screenRect.y, screenRect.x + width * t, screenRect.w);
    UIRenderer::DrawQuadRotated(fillRect, rect.computedRotation, slider.fillColor, 0, 4.0f, rectCenter);

    const float handleW = 12.0f;
    const float handleX = screenRect.x + width * t - handleW * 0.5f;
    const glm::vec4 handleRect = glm::vec4(handleX, screenRect.y - 2.0f, handleX + handleW, screenRect.w + 2.0f);
    UIRenderer::DrawQuadRotated(handleRect, rect.computedRotation, slider.handleColor, 0, 6.0f, rectCenter);
}

void DrawProgressBarWidget(const UIProgressBarComponent& pb, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    const uint32_t bgTexId = ResolveTextureID(pb.backgroundTextureUUID);
    const uint32_t fillTexId = ResolveTextureID(pb.fillTextureUUID);

    UIRenderer::DrawQuadRotated(screenRect, rect.computedRotation, pb.backgroundColor, bgTexId, pb.cornerRadius, rectCenter);

    const float width = screenRect.z - screenRect.x;
    const float height = screenRect.w - screenRect.y;
    const float t = std::clamp(pb.value, 0.0f, 1.0f);

    glm::vec4 fillRect = screenRect;
    switch (pb.direction)
    {
    case UIProgressBarDirection::LeftToRight:
        fillRect = glm::vec4(screenRect.x, screenRect.y, screenRect.x + width * t, screenRect.w);
        break;
    case UIProgressBarDirection::RightToLeft:
        fillRect = glm::vec4(screenRect.z - width * t, screenRect.y, screenRect.z, screenRect.w);
        break;
    case UIProgressBarDirection::BottomToTop:
        fillRect = glm::vec4(screenRect.x, screenRect.y, screenRect.z, screenRect.y + height * t);
        break;
    case UIProgressBarDirection::TopToBottom:
        fillRect = glm::vec4(screenRect.x, screenRect.w - height * t, screenRect.z, screenRect.w);
        break;
    }

    UIRenderer::DrawQuadRotated(fillRect, rect.computedRotation, pb.fillColor, fillTexId, pb.cornerRadius, rectCenter);
    DrawRectBorder(screenRect, rect.computedRotation, rectCenter, pb.borderThickness, pb.borderColor);

    if (pb.showPercentageText)
    {
        const std::string pctText = std::to_string(static_cast<int>(t * 100.0f + 0.5f)) + "%";
        UIRenderer::DrawTextString(pctText, rectCenter, pb.percentageFontSize, pb.percentageTextColor, TextAlignment::Center, rect.computedRotation, rectCenter, nullptr, true);
    }
}

void DrawTextInputWidget(const UITextInputComponent& input, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    UIRenderer::DrawQuadRotated(screenRect, rect.computedRotation, input.backgroundColor, 0, input.cornerRadius, rectCenter);

    if (input.borderThickness > 0.0f)
    {
        const glm::vec4 bColor = input.isFocused
            ? input.focusedBorderColor
            : (input.isHovered ? input.focusedBorderColor * 0.8f : input.borderColor);
        DrawRectBorder(screenRect, rect.computedRotation, rectCenter, input.borderThickness, bColor);
    }

    const glm::vec2 textPos = { screenRect.x + input.textPadding.x, rectCenter.y };
    const float maxW = screenRect.z - textPos.x - 4.0f;
    if (input.text.empty())
    {
        UIRenderer::DrawTextString(input.placeholder, textPos, input.fontSize, input.placeholderColor, TextAlignment::Left, rect.computedRotation, rectCenter, nullptr, false, false, 0.0f, glm::vec4(0), maxW);
    }
    else
    {
        const std::string displayText = input.isPassword ? std::string(input.text.length(), '*') : input.text;
        UIRenderer::DrawTextString(displayText, textPos, input.fontSize, input.textColor, TextAlignment::Left, rect.computedRotation, rectCenter, nullptr, false, false, 0.0f, glm::vec4(0), maxW);
    }

    if (input.isFocused && input.cursorVisible)
    {
        const float cursorOffset = input.cursorPosition * (input.fontSize * 0.52f);
        const glm::vec4 cursorRect = glm::vec4(
            textPos.x + cursorOffset,
            rectCenter.y - input.fontSize * 0.45f,
            textPos.x + cursorOffset + 2.0f,
            rectCenter.y + input.fontSize * 0.45f
        );
        UIRenderer::DrawQuadRotated(cursorRect, rect.computedRotation, input.cursorColor, 0, 0.0f, rectCenter);
    }
}

void DrawTabContainerWidget(const UITabContainerComponent& tabs, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    const float viewW = screenRect.z - screenRect.x;
    const int numTabs = static_cast<int>(tabs.tabTitles.size());

    const glm::vec4 contentRect = glm::vec4(screenRect.x, screenRect.y, screenRect.z, screenRect.w - tabs.tabHeight);
    UIRenderer::DrawQuadRotated(contentRect, rect.computedRotation, tabs.contentBackgroundColor, 0, tabs.contentCornerRadius, rectCenter);

    if (numTabs <= 0)
        return;

    const float tabW = (viewW - (tabs.tabSpacing * (numTabs - 1))) / static_cast<float>(numTabs);
    const float tabTop = screenRect.w;
    const float tabBottom = tabTop - tabs.tabHeight;

    for (int i = 0; i < numTabs; i++)
    {
        const float tabLeft = screenRect.x + i * (tabW + tabs.tabSpacing);
        const glm::vec4 tabRect = glm::vec4(tabLeft, tabBottom, tabLeft + tabW, tabTop);
        const glm::vec4 tabCol = (i == tabs.activeTabIndex)
            ? tabs.tabActiveColor
            : ((i == tabs.hoveredTabIndex) ? tabs.tabHoverColor : tabs.tabNormalColor);
        UIRenderer::DrawQuadRotated(tabRect, rect.computedRotation, tabCol, 0, tabs.tabCornerRadius, rectCenter);

        const glm::vec2 tabTextCenter = { (tabRect.x + tabRect.z) * 0.5f, (tabRect.y + tabRect.w) * 0.5f };
        UIRenderer::DrawTextString(tabs.tabTitles[i], tabTextCenter, tabs.tabFontSize, tabs.tabTextColor, TextAlignment::Center, rect.computedRotation, rectCenter, nullptr, (i == tabs.activeTabIndex));
    }
}

void DrawCheckboxWidget(const UICheckboxComponent& cb, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    const float boxSize = (cb.boxSize > 0.0f) ? cb.boxSize : 20.0f;
    const float boxY = rectCenter.y - boxSize * 0.5f;
    const glm::vec4 boxRect = glm::vec4(screenRect.x, boxY, screenRect.x + boxSize, boxY + boxSize);

    glm::vec4 bColor = cb.boxColor;
    if (!cb.interactable) bColor *= 0.6f;
    else if (cb.isHovered) bColor += glm::vec4(0.1f, 0.1f, 0.1f, 0.0f);
    UIRenderer::DrawQuadRotated(boxRect, rect.computedRotation, bColor, 0, 4.0f, rectCenter);

    if (cb.isChecked)
    {
        const float innerMargin = boxSize * 0.25f;
        const glm::vec4 checkRect = glm::vec4(boxRect.x + innerMargin, boxRect.y + innerMargin, boxRect.z - innerMargin, boxRect.w - innerMargin);
        UIRenderer::DrawQuadRotated(checkRect, rect.computedRotation, cb.checkmarkColor, 0, 2.0f, rectCenter);
    }

    if (!cb.label.empty())
    {
        const glm::vec2 labelPos = { screenRect.x + boxSize + 8.0f, rectCenter.y };
        const float maxW = std::max(0.0f, screenRect.z - labelPos.x);
        UIRenderer::DrawTextString(cb.label, labelPos, cb.fontSize, cb.textColor, TextAlignment::Left, rect.computedRotation, rectCenter, nullptr, false, false, 0.0f, glm::vec4(0), maxW);
    }
}

void DrawTextWidget(const UITextComponent& textComp, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    const glm::vec4& screenRect = rect.computedScreenRect;
    glm::vec2 pos = { screenRect.x, rectCenter.y };

    if (textComp.alignment == TextAlignment::Center) pos.x = rectCenter.x;
    else if (textComp.alignment == TextAlignment::Right) pos.x = screenRect.z;

    if (textComp.verticalAlignment == TextVerticalAlignment::Top) pos.y = screenRect.w;
    else if (textComp.verticalAlignment == TextVerticalAlignment::Bottom) pos.y = screenRect.y;

    const float maxW = textComp.wordWrap ? (screenRect.z - screenRect.x) : 0.0f;
    UIRenderer::DrawTextString(textComp.text, pos, textComp.fontSize, textComp.color, textComp.alignment, rect.computedRotation, rectCenter, nullptr, textComp.isBold, textComp.isOutline, textComp.outlineSize, textComp.outlineColor, maxW, textComp.lineSpacing, textComp.characterSpacing, textComp.verticalAlignment);
}

void DrawScrollRectScrollbar(const UIScrollRectComponent& scroll, const RectTransformComponent& rect, const glm::vec2& rectCenter)
{
    glm::vec4 trackRect(0.0f);
    glm::vec4 thumbRect(0.0f);
    if (!UILayout::ComputeVerticalScrollbarRects(rect.computedScreenRect, scroll, trackRect, thumbRect))
        return;

    UIRenderer::DrawQuadRotated(trackRect, rect.computedRotation, scroll.trackColor, 0, scroll.cornerRadius, rectCenter);
    const glm::vec4 thumbCol = (scroll.isDraggingVertical || scroll.isThumbHovered) ? scroll.thumbHoverColor : scroll.thumbColor;
    UIRenderer::DrawQuadRotated(thumbRect, rect.computedRotation, thumbCol, 0, scroll.cornerRadius, rectCenter);
}

void ConfigureCanvasDepthState(const UICanvasComponent& canvas, Camera* camera, bool depthWriteOnWorldSpace)
{
    const bool isWorldSpace = (canvas.mode == CanvasMode::WorldSpace && camera != nullptr);
    if (isWorldSpace && canvas.depthTest)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(depthWriteOnWorldSpace ? GL_TRUE : GL_FALSE);
    }
    else
    {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
    }
}

} // namespace

void UIRenderPass::Render(Scene* scene, float viewportWidth, float viewportHeight, Camera* camera)
{
    if (!scene) return;

    UILayout::UpdateCanvasLayouts(scene, viewportWidth, viewportHeight);

    GLStateScope glState;

    if (!camera && Engine::Get())
        camera = Engine::Get()->GetCamera();

    const std::vector<UICanvasEntry> canvases = UILayout::CollectSortedCanvases(scene);
    if (canvases.empty())
    {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        UIRenderer::Begin(viewportWidth, viewportHeight);
        auto rectView = scene->GetRegistry().view<RectTransformComponent>();
        for (auto entity : rectView)
        {
            entt::entity parent = scene->GetParent(entity);
            if (parent == entt::null || !scene->HasComponent<RectTransformComponent>(parent))
            {
                RenderEntityRecursively(scene, entity);
            }
        }
        UIRenderer::End();
        return;
    }

    for (const auto& canvasEntry : canvases)
    {
        const entt::entity canvasEntity = canvasEntry.entity;
        const auto& canvas = scene->GetComponent<UICanvasComponent>(canvasEntity);
        const glm::mat4 projMatrix = UILayout::ComputeCanvasProjection(scene, canvasEntity, canvas, viewportWidth, viewportHeight, camera);

        ConfigureCanvasDepthState(canvas, camera, false);

        UIRenderer::Begin(viewportWidth, viewportHeight, projMatrix);
        RenderEntityRecursively(scene, canvasEntity);
        UIRenderer::End();
    }
}

void UIRenderPass::RenderEntityIDs(Scene* scene, float viewportWidth, float viewportHeight, Camera* camera)
{
    if (!scene) return;

    UILayout::UpdateCanvasLayouts(scene, viewportWidth, viewportHeight);

    static std::shared_ptr<Shader> s_UIEntityShader = nullptr;
    if (!s_UIEntityShader)
        s_UIEntityShader = std::make_shared<Shader>("UI_EntityBuffer", ENGINE_PATH("Shaders\\ui_entitybuffer.glsl"));

    if (!camera && Engine::Get())
        camera = Engine::Get()->GetCamera();

    GLStateScope glState;
    glDisable(GL_BLEND);

    const std::vector<UICanvasEntry> canvases = UILayout::CollectSortedCanvases(scene);
    if (canvases.empty())
    {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        UIRenderer::Begin(viewportWidth, viewportHeight, glm::mat4(1.0f), s_UIEntityShader);
        auto rectView = scene->GetRegistry().view<RectTransformComponent>();
        for (auto entity : rectView)
        {
            entt::entity parent = scene->GetParent(entity);
            if (parent == entt::null || !scene->HasComponent<RectTransformComponent>(parent))
            {
                RenderEntityIDRecursively(scene, entity, s_UIEntityShader);
            }
        }
        UIRenderer::End();
        return;
    }

    for (const auto& canvasEntry : canvases)
    {
        const entt::entity canvasEntity = canvasEntry.entity;
        const auto& canvas = scene->GetComponent<UICanvasComponent>(canvasEntity);
        const glm::mat4 projMatrix = UILayout::ComputeCanvasProjection(scene, canvasEntity, canvas, viewportWidth, viewportHeight, camera);

        ConfigureCanvasDepthState(canvas, camera, true);

        UIRenderer::Begin(viewportWidth, viewportHeight, projMatrix, s_UIEntityShader);
        RenderEntityIDRecursively(scene, canvasEntity, s_UIEntityShader);
        UIRenderer::End();
    }
}

void UIRenderPass::RenderSelectionMask(Scene* scene, entt::entity selectedEntity, float viewportWidth, float viewportHeight, Camera* camera)
{
    if (!scene || !scene->GetRegistry().valid(selectedEntity)) return;

    UILayout::UpdateCanvasLayouts(scene, viewportWidth, viewportHeight);

    if (!scene->HasComponent<RectTransformComponent>(selectedEntity)) return;

    if (!camera && Engine::Get())
        camera = Engine::Get()->GetCamera();

    entt::entity canvasEntity = selectedEntity;
    while (canvasEntity != entt::null && !scene->HasComponent<UICanvasComponent>(canvasEntity))
    {
        canvasEntity = scene->GetParent(canvasEntity);
    }

    glm::mat4 projMatrix = glm::ortho(0.0f, viewportWidth, 0.0f, viewportHeight, -100.0f, 100.0f);
    if (canvasEntity != entt::null && scene->HasComponent<UICanvasComponent>(canvasEntity))
    {
        const auto& canvas = scene->GetComponent<UICanvasComponent>(canvasEntity);
        projMatrix = UILayout::ComputeCanvasProjection(scene, canvasEntity, canvas, viewportWidth, viewportHeight, camera);
    }

    GLStateScope glState;

    const auto& rect = scene->GetComponent<RectTransformComponent>(selectedEntity);
    UIRenderer::Begin(viewportWidth, viewportHeight, projMatrix);
    UIRenderer::DrawQuadRotated(rect.computedScreenRect, rect.computedRotation, glm::vec4(1.0f));
    UIRenderer::End();
}

void UIRenderPass::RenderEntityRecursively(Scene* scene, entt::entity entity)
{
    if (!scene->IsEntityActive(entity))
        return;

    const bool hasRect = scene->HasComponent<RectTransformComponent>(entity);
    if (hasRect)
    {
        const auto& rect = scene->GetComponent<RectTransformComponent>(entity);
        const glm::vec4& screenRect = rect.computedScreenRect;
        const glm::vec2 rectCenter = { (screenRect.x + screenRect.z) * 0.5f, (screenRect.y + screenRect.w) * 0.5f };

        if (scene->HasComponent<UIButtonComponent>(entity))
            DrawButtonWidget(scene, entity, rect, rectCenter);
        else if (scene->HasComponent<UIImageComponent>(entity))
            DrawImageWidget(scene->GetComponent<UIImageComponent>(entity), rect);

        if (scene->HasComponent<UIPanelComponent>(entity))
            DrawPanelWidget(scene->GetComponent<UIPanelComponent>(entity), rect, rectCenter);

        if (scene->HasComponent<UISliderComponent>(entity))
            DrawSliderWidget(scene->GetComponent<UISliderComponent>(entity), rect, rectCenter);

        if (scene->HasComponent<UIProgressBarComponent>(entity))
            DrawProgressBarWidget(scene->GetComponent<UIProgressBarComponent>(entity), rect, rectCenter);

        if (scene->HasComponent<UITextInputComponent>(entity))
            DrawTextInputWidget(scene->GetComponent<UITextInputComponent>(entity), rect, rectCenter);

        if (scene->HasComponent<UITabContainerComponent>(entity))
            DrawTabContainerWidget(scene->GetComponent<UITabContainerComponent>(entity), rect, rectCenter);

        if (scene->HasComponent<UICheckboxComponent>(entity))
            DrawCheckboxWidget(scene->GetComponent<UICheckboxComponent>(entity), rect, rectCenter);

        if (scene->HasComponent<UITextComponent>(entity))
            DrawTextWidget(scene->GetComponent<UITextComponent>(entity), rect, rectCenter);
    }

    bool clipScissor = false;
    if (scene->HasComponent<UIScrollRectComponent>(entity))
        clipScissor = true;
    else if (scene->HasComponent<UIPanelComponent>(entity))
        clipScissor = scene->GetComponent<UIPanelComponent>(entity).clipChildren;

    if (hasRect && clipScissor)
        UIRenderer::PushScissorRect(scene->GetComponent<RectTransformComponent>(entity).computedScreenRect);

    if (scene->HasComponent<SceneTreeComponent>(entity))
    {
        const auto& children = scene->GetComponent<SceneTreeComponent>(entity).children;
        if (scene->HasComponent<UITabContainerComponent>(entity))
        {
            const auto& tabs = scene->GetComponent<UITabContainerComponent>(entity);
            if (tabs.activeTabIndex >= 0 && tabs.activeTabIndex < static_cast<int>(children.size()))
            {
                RenderEntityRecursively(scene, children[tabs.activeTabIndex]);
            }
            else
            {
                for (auto child : children)
                    RenderEntityRecursively(scene, child);
            }
        }
        else
        {
            for (auto child : children)
                RenderEntityRecursively(scene, child);
        }
    }

    if (hasRect && clipScissor)
        UIRenderer::PopScissorRect();

    if (hasRect && scene->HasComponent<UIScrollRectComponent>(entity))
    {
        const auto& rect = scene->GetComponent<RectTransformComponent>(entity);
        const glm::vec2 rectCenter = { (rect.computedScreenRect.x + rect.computedScreenRect.z) * 0.5f, (rect.computedScreenRect.y + rect.computedScreenRect.w) * 0.5f };
        DrawScrollRectScrollbar(scene->GetComponent<UIScrollRectComponent>(entity), rect, rectCenter);
    }
}

void UIRenderPass::RenderEntityIDRecursively(Scene* scene, entt::entity entity, std::shared_ptr<Shader> shader)
{
    if (!scene->IsEntityActive(entity))
        return;

    if (scene->HasComponent<RectTransformComponent>(entity) && UILayout::HasAnyUIComponent(scene, entity))
    {
        const auto& rect = scene->GetComponent<RectTransformComponent>(entity);
        shader->use();
        shader->setUInt("u_EntityID", static_cast<uint32_t>(entity));
        UIRenderer::DrawQuadRotated(rect.computedScreenRect, rect.computedRotation, glm::vec4(1.0f));
        UIRenderer::End();
    }

    if (scene->HasComponent<SceneTreeComponent>(entity))
    {
        const auto& children = scene->GetComponent<SceneTreeComponent>(entity).children;
        for (auto child : children)
        {
            RenderEntityIDRecursively(scene, child, shader);
        }
    }
}

}
