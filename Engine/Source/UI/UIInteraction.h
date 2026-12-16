#pragma once

#include <glm/glm.hpp>
#include <entt/entt.h>

namespace rv {

class Scene;

class UIInteraction
{
public:
    static void UpdateInteractions(Scene* scene, float dt, const glm::vec2& viewportSize, const glm::vec2& mousePos, bool mousePressed, bool mouseHeld, bool mouseReleased);
};

}
