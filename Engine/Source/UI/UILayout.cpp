#include "rvelapch.h"
#include "UILayout.h"
#include "Scene/Scene.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/UIComponents.h"
#include "Renderer/Camera.h"
#include <algorithm>
#include <cmath>
#include <glm/gtx/norm.hpp>

namespace rv {

namespace {

void EnsureRectTransformsForUIEntities(Scene* scene)
{
    auto& registry = scene->GetRegistry();
    std::vector<entt::entity> missing;
    for (auto entity : registry.view<entt::entity>())
    {
        if (!scene->HasComponent<RectTransformComponent>(entity) && UILayout::HasAnyUIComponent(scene, entity))
        {
            missing.push_back(entity);
        }
    }

    for (auto entity : missing)
    {
        scene->AddComponent<RectTransformComponent>(entity);
    }
}

void ApplyLayoutGroup(Scene* scene, entt::entity entity, const std::vector<entt::entity>& children, const glm::vec2& currentSize)
{
    const auto& lg = scene->GetComponent<UILayoutGroupComponent>(entity);
    const float usableW = std::max(0.0f, currentSize.x - lg.padding.x - lg.padding.z);
    const float usableH = std::max(0.0f, currentSize.y - lg.padding.y - lg.padding.w);

    if (lg.type == UILayoutType::Vertical)
    {
        float currentTopY = currentSize.y - lg.padding.y;
        for (auto child : children)
        {
            if (!scene->IsEntityActive(child) || !scene->HasComponent<RectTransformComponent>(child))
                continue;

            auto& childRect = scene->GetComponent<RectTransformComponent>(child);
            if (lg.controlChildWidth)
                childRect.size.x = usableW;

            const float childW = childRect.size.x * childRect.scale.x;
            const float childH = childRect.size.y * childRect.scale.y;

            float childX = lg.padding.x;
            if (lg.alignment == UIChildAlignment::Center)
                childX += (usableW - childW) * 0.5f;
            else if (lg.alignment == UIChildAlignment::End)
                childX += usableW - childW;

            childRect.anchorMin = { 0.0f, 0.0f };
            childRect.anchorMax = { 0.0f, 0.0f };
            childRect.pivot = { 0.0f, 0.0f };
            childRect.position = { childX, currentTopY - childH };

            currentTopY -= (childH + lg.spacing);
        }
        return;
    }

    float currentLeftX = lg.padding.x;
    for (auto child : children)
    {
        if (!scene->IsEntityActive(child) || !scene->HasComponent<RectTransformComponent>(child))
            continue;

        auto& childRect = scene->GetComponent<RectTransformComponent>(child);
        if (lg.controlChildHeight)
            childRect.size.y = usableH;

        const float childW = childRect.size.x * childRect.scale.x;
        const float childH = childRect.size.y * childRect.scale.y;

        float childY = lg.padding.w;
        if (lg.alignment == UIChildAlignment::Center)
            childY += (usableH - childH) * 0.5f;
        else if (lg.alignment == UIChildAlignment::End)
            childY += usableH - childH;

        childRect.anchorMin = { 0.0f, 0.0f };
        childRect.anchorMax = { 0.0f, 0.0f };
        childRect.pivot = { 0.0f, 0.0f };
        childRect.position = { currentLeftX, childY };

        currentLeftX += (childW + lg.spacing);
    }
}

} // namespace

glm::vec2 UILayout::RotatePoint(const glm::vec2& point, const glm::vec2& pivot, float rotationDegrees)
{
    if (rotationDegrees == 0.0f) return point;
    const float rad = glm::radians(rotationDegrees);
    const float cosR = std::cos(rad);
    const float sinR = std::sin(rad);

    const float dx = point.x - pivot.x;
    const float dy = point.y - pivot.y;

    return glm::vec2(
        pivot.x + dx * cosR - dy * sinR,
        pivot.y + dx * sinR + dy * cosR
    );
}

glm::vec2 UILayout::ScreenToRectSpace(const glm::vec2& point, const glm::vec4& rect, float rotationDegrees)
{
    if (rotationDegrees == 0.0f)
        return point;

    const glm::vec2 center = { (rect.x + rect.z) * 0.5f, (rect.y + rect.w) * 0.5f };
    return RotatePoint(point, center, -rotationDegrees);
}

bool UILayout::IsPointInRect(const glm::vec2& point, const glm::vec4& rect, float rotationDegrees)
{
    const glm::vec2 localPoint = ScreenToRectSpace(point, rect, rotationDegrees);
    return localPoint.x >= rect.x && localPoint.x <= rect.z &&
           localPoint.y >= rect.y && localPoint.y <= rect.w;
}

bool UILayout::HasAnyUIComponent(Scene* scene, entt::entity entity)
{
    if (!scene) return false;
    return scene->HasComponent<UIButtonComponent>(entity) ||
           scene->HasComponent<UIImageComponent>(entity) ||
           scene->HasComponent<UITextComponent>(entity) ||
           scene->HasComponent<UISliderComponent>(entity) ||
           scene->HasComponent<UIProgressBarComponent>(entity) ||
           scene->HasComponent<UICheckboxComponent>(entity) ||
           scene->HasComponent<UIPanelComponent>(entity) ||
           scene->HasComponent<UITextInputComponent>(entity) ||
           scene->HasComponent<UIScrollRectComponent>(entity) ||
           scene->HasComponent<UITabContainerComponent>(entity);
}

bool UILayout::ComputeVerticalScrollbarRects(const glm::vec4& screenRect, const UIScrollRectComponent& scroll, glm::vec4& outTrackRect, glm::vec4& outThumbRect)
{
    const float viewH = screenRect.w - screenRect.y;
    if (!scroll.showScrollbar || !scroll.vertical || scroll.contentSize.y <= viewH || viewH <= 0.0f)
        return false;

    outTrackRect = glm::vec4(screenRect.z - scroll.scrollbarWidth, screenRect.y, screenRect.z, screenRect.w);
    const float thumbH = std::max(20.0f, viewH * (viewH / scroll.contentSize.y));
    const float maxTravel = viewH - thumbH;
    const float thumbY = screenRect.w - thumbH - (scroll.scrollPosition.y * maxTravel);
    outThumbRect = glm::vec4(outTrackRect.x, thumbY, outTrackRect.z, thumbY + thumbH);
    return true;
}

std::vector<UICanvasEntry> UILayout::CollectSortedCanvases(Scene* scene)
{
    std::vector<UICanvasEntry> canvases;
    if (!scene) return canvases;

    auto canvasView = scene->GetRegistry().view<UICanvasComponent>();
    for (auto canvasEntity : canvasView)
    {
        const auto& canvas = canvasView.get<UICanvasComponent>(canvasEntity);
        canvases.push_back({ canvasEntity, canvas.sortOrder });
    }

    std::stable_sort(canvases.begin(), canvases.end(), [](const UICanvasEntry& a, const UICanvasEntry& b) {
        return a.sortOrder < b.sortOrder;
    });

    return canvases;
}

glm::mat4 UILayout::CalculateWorldSpaceCanvasMatrix(Scene* scene, entt::entity canvasEntity, const UICanvasComponent& canvas, Camera* camera)
{
    glm::mat4 canvasWorldMatrix(1.0f);
    if (!scene || !scene->HasComponent<TransformComponent>(canvasEntity)) return canvasWorldMatrix;

    auto& tc = scene->GetComponent<TransformComponent>(canvasEntity);
    glm::vec3 canvasPos = tc.GetWorldPosition();
    glm::vec3 scale = tc.GetScale();

    if (canvas.constantScreenSize && camera != nullptr)
    {
        float dist = glm::distance(camera->Position, canvasPos);
        if (dist < 0.001f) dist = 0.001f;
        scale *= (dist * 0.1f * canvas.constantScaleFactor);
    }

    if (canvas.billboardMode == BillboardMode::Spherical && camera != nullptr)
    {
        glm::mat4 view = camera->GetViewMatrix();
        glm::vec3 camRight = glm::vec3(view[0][0], view[1][0], view[2][0]);
        glm::vec3 camUp = glm::vec3(view[0][1], view[1][1], view[2][1]);
        glm::vec3 camForward = -glm::vec3(view[0][2], view[1][2], view[2][2]);

        glm::mat4 billboardRot(1.0f);
        billboardRot[0] = glm::vec4(camRight, 0.0f);
        billboardRot[1] = glm::vec4(camUp, 0.0f);
        billboardRot[2] = glm::vec4(-camForward, 0.0f);
        billboardRot[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);

        canvasWorldMatrix = glm::translate(glm::mat4(1.0f), canvasPos) * billboardRot * glm::scale(glm::mat4(1.0f), scale);
    }
    else if (canvas.billboardMode == BillboardMode::Cylindrical && camera != nullptr)
    {
        glm::vec3 camPos = camera->Position;
        glm::vec3 dir = camPos - canvasPos;
        dir.y = 0.0f;
        float yaw = 0.0f;
        if (glm::length2(dir) > 0.0001f) {
            dir = glm::normalize(dir);
            yaw = std::atan2(dir.x, dir.z);
        }
        glm::mat4 rotY = glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        canvasWorldMatrix = glm::translate(glm::mat4(1.0f), canvasPos) * rotY * glm::scale(glm::mat4(1.0f), scale);
    }
    else
    {
        if (canvas.constantScreenSize && camera != nullptr) {
            canvasWorldMatrix = glm::translate(glm::mat4(1.0f), canvasPos) * glm::mat4_cast(tc.GetWorldRotation()) * glm::scale(glm::mat4(1.0f), scale);
        } else {
            canvasWorldMatrix = tc.GetWorldMatrix();
        }
    }

    return canvasWorldMatrix;
}

glm::mat4 UILayout::ComputeCanvasProjection(Scene* scene, entt::entity canvasEntity, const UICanvasComponent& canvas, float viewportWidth, float viewportHeight, Camera* camera)
{
    if (canvas.mode == CanvasMode::WorldSpace && camera != nullptr)
    {
        const glm::mat4 canvasWorldMatrix = CalculateWorldSpaceCanvasMatrix(scene, canvasEntity, canvas, camera);
        const glm::mat4 scaleMatrix = glm::scale(glm::mat4(1.0f), glm::vec3(0.01f, 0.01f, 0.01f));
        const glm::mat4 viewProj = camera->GetProjectionMatrix() * camera->GetViewMatrix();
        return viewProj * canvasWorldMatrix * scaleMatrix;
    }

    return glm::ortho(0.0f, viewportWidth, 0.0f, viewportHeight, -100.0f, 100.0f);
}

void UILayout::UpdateLayoutRecursively(Scene* scene, entt::entity entity, const glm::vec2& parentPos, const glm::vec2& parentSize, const glm::vec2& parentCenter, float parentRotation)
{
    glm::vec2 currentPos = parentPos;
    glm::vec2 currentSize = parentSize;
    glm::vec2 currentCenter = parentCenter;
    float currentRotation = parentRotation;

    if (scene->HasComponent<RectTransformComponent>(entity))
    {
        auto& rect = scene->GetComponent<RectTransformComponent>(entity);
        const glm::vec4 unrotatedRect = rect.CalculateScreenRect(parentPos, parentSize);
        const float width = unrotatedRect.z - unrotatedRect.x;
        const float height = unrotatedRect.w - unrotatedRect.y;
        const glm::vec2 unrotatedCenter = { (unrotatedRect.x + unrotatedRect.z) * 0.5f, (unrotatedRect.y + unrotatedRect.w) * 0.5f };

        currentCenter = RotatePoint(unrotatedCenter, parentCenter, parentRotation);
        currentRotation = parentRotation + rect.rotation;

        rect.computedScreenRect = glm::vec4(
            currentCenter.x - width * 0.5f,
            currentCenter.y - height * 0.5f,
            currentCenter.x + width * 0.5f,
            currentCenter.y + height * 0.5f
        );
        rect.computedRotation = currentRotation;

        currentPos = { unrotatedRect.x, unrotatedRect.y };
        currentSize = { width, height };
    }

    if (!scene->HasComponent<SceneTreeComponent>(entity))
        return;

    const auto& children = scene->GetComponent<SceneTreeComponent>(entity).children;

    if (scene->HasComponent<UILayoutGroupComponent>(entity))
    {
        ApplyLayoutGroup(scene, entity, children, currentSize);
    }

    glm::vec2 childParentPos = currentPos;
    glm::vec2 childParentSize = currentSize;

    if (scene->HasComponent<UIScrollRectComponent>(entity))
    {
        const auto& scroll = scene->GetComponent<UIScrollRectComponent>(entity);
        const float maxScrollX = std::max(0.0f, scroll.contentSize.x - currentSize.x);
        const float maxScrollY = std::max(0.0f, scroll.contentSize.y - currentSize.y);
        const float offsetX = -std::clamp(scroll.scrollPosition.x, 0.0f, 1.0f) * maxScrollX;
        const float offsetY = std::clamp(scroll.scrollPosition.y, 0.0f, 1.0f) * maxScrollY;
        childParentPos.x += offsetX;
        childParentPos.y += offsetY;
    }

    if (scene->HasComponent<UITabContainerComponent>(entity))
    {
        const auto& tabs = scene->GetComponent<UITabContainerComponent>(entity);
        childParentSize.y = std::max(10.0f, currentSize.y - tabs.tabHeight);
    }

    for (auto child : children)
    {
        UpdateLayoutRecursively(scene, child, childParentPos, childParentSize, currentCenter, currentRotation);
    }
}

void UILayout::UpdateCanvasLayouts(Scene* scene, float viewportWidth, float viewportHeight)
{
    if (!scene) return;

    EnsureRectTransformsForUIEntities(scene);

    const glm::vec2 viewportSize = { viewportWidth, viewportHeight };

    auto canvasView = scene->GetRegistry().view<UICanvasComponent>();
    if (canvasView.empty())
    {
        auto rectView = scene->GetRegistry().view<RectTransformComponent>();
        for (auto entity : rectView)
        {
            entt::entity parent = scene->GetParent(entity);
            if (parent == entt::null || !scene->HasComponent<RectTransformComponent>(parent))
            {
                UpdateLayoutRecursively(scene, entity, { 0.0f, 0.0f }, viewportSize, { viewportSize.x * 0.5f, viewportSize.y * 0.5f }, 0.0f);
            }
        }
        return;
    }

    for (auto canvasEntity : canvasView)
    {
        const auto& canvas = canvasView.get<UICanvasComponent>(canvasEntity);

        glm::vec2 canvasPos = { 0.0f, 0.0f };
        glm::vec2 canvasSize = viewportSize;
        glm::vec2 canvasCenter = { viewportSize.x * 0.5f, viewportSize.y * 0.5f };
        float canvasRotation = 0.0f;

        if (canvas.mode == CanvasMode::WorldSpace)
        {
            float canvasW = 400.0f;
            float canvasH = 200.0f;
            if (scene->HasComponent<RectTransformComponent>(canvasEntity))
            {
                auto& canvasRect = scene->GetComponent<RectTransformComponent>(canvasEntity);
                canvasW = canvasRect.size.x > 0.0f ? canvasRect.size.x : 400.0f;
                canvasH = canvasRect.size.y > 0.0f ? canvasRect.size.y : 200.0f;
                canvasRect.computedScreenRect = glm::vec4(-canvasW * 0.5f, -canvasH * 0.5f, canvasW * 0.5f, canvasH * 0.5f);
                canvasRect.computedRotation = canvasRect.rotation;
                canvasRotation = canvasRect.rotation;
            }
            canvasPos = { -canvasW * 0.5f, -canvasH * 0.5f };
            canvasSize = { canvasW, canvasH };
            canvasCenter = { 0.0f, 0.0f };
        }
        else if (scene->HasComponent<RectTransformComponent>(canvasEntity))
        {
            auto& canvasRect = scene->GetComponent<RectTransformComponent>(canvasEntity);
            canvasRect.computedScreenRect = glm::vec4(0.0f, 0.0f, viewportSize.x, viewportSize.y);
            canvasRect.computedRotation = canvasRect.rotation;
            canvasPos = { canvasRect.computedScreenRect.x, canvasRect.computedScreenRect.y };
            canvasSize = { canvasRect.computedScreenRect.z - canvasRect.computedScreenRect.x, canvasRect.computedScreenRect.w - canvasRect.computedScreenRect.y };
            canvasCenter = { (canvasRect.computedScreenRect.x + canvasRect.computedScreenRect.z) * 0.5f, (canvasRect.computedScreenRect.y + canvasRect.computedScreenRect.w) * 0.5f };
            canvasRotation = canvasRect.rotation;
        }

        if (scene->HasComponent<SceneTreeComponent>(canvasEntity))
        {
            const auto& children = scene->GetComponent<SceneTreeComponent>(canvasEntity).children;
            for (auto child : children)
            {
                UpdateLayoutRecursively(scene, child, canvasPos, canvasSize, canvasCenter, canvasRotation);
            }
        }
    }
}

}
