#pragma once

#include <glm/glm.hpp>
#include <entt/entt.hpp>
#include <vector>

namespace rv {

class Scene;
class Camera;
struct UICanvasComponent;
struct UIScrollRectComponent;

struct UICanvasEntry
{
    entt::entity entity = entt::null;
    int sortOrder = 0;
};

class UILayout
{
public:
    static glm::vec2 RotatePoint(const glm::vec2& point, const glm::vec2& pivot, float rotationDegrees);
    static glm::vec2 ScreenToRectSpace(const glm::vec2& point, const glm::vec4& rect, float rotationDegrees = 0.0f);
    static bool IsPointInRect(const glm::vec2& point, const glm::vec4& rect, float rotationDegrees = 0.0f);
    static bool HasAnyUIComponent(Scene* scene, entt::entity entity);
    static bool ComputeVerticalScrollbarRects(const glm::vec4& screenRect, const UIScrollRectComponent& scroll, glm::vec4& outTrackRect, glm::vec4& outThumbRect);

    static std::vector<UICanvasEntry> CollectSortedCanvases(Scene* scene);
    static glm::mat4 CalculateWorldSpaceCanvasMatrix(Scene* scene, entt::entity canvasEntity, const UICanvasComponent& canvas, Camera* camera);
    static glm::mat4 ComputeCanvasProjection(Scene* scene, entt::entity canvasEntity, const UICanvasComponent& canvas, float viewportWidth, float viewportHeight, Camera* camera);

    static void UpdateLayoutRecursively(Scene* scene, entt::entity entity, const glm::vec2& parentPos, const glm::vec2& parentSize, const glm::vec2& parentCenter, float parentRotation);
    static void UpdateCanvasLayouts(Scene* scene, float viewportWidth, float viewportHeight);
};

}
