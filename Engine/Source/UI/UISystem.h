#pragma once

#include <glm/glm.hpp>
#include <entt/entt.hpp>

namespace rv {

class Scene;
class Camera;

class UISystem
{
public:
    UISystem() = default;
    ~UISystem() = default;

    void Init();
    void Shutdown();

    void Update(Scene* scene, float dt, const glm::vec2& viewportSize, const glm::vec2& mousePos, bool mousePressed, bool mouseHeld, bool mouseReleased);
    void Render(Scene* scene, float viewportWidth, float viewportHeight, Camera* camera = nullptr);
    void RenderEntityIDs(Scene* scene, float viewportWidth, float viewportHeight, Camera* camera = nullptr);
    void RenderSelectionMask(Scene* scene, entt::entity selectedEntity, float viewportWidth, float viewportHeight, Camera* camera = nullptr);
};

}
