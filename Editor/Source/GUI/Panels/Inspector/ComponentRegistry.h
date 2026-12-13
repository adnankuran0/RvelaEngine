#pragma once

#include "Render/IconLibrary.h"
#include <entt/entt.h>
#include <functional>
#include <string>
#include <vector>

namespace rv {

class Scene;

struct ComponentEntry
{
    std::string name;
    std::string category;
    EditorIcon icon = EditorIcon::Mesh;
    std::function<bool(const entt::registry&, entt::entity)> has;
    std::function<void(Scene*, entt::registry&, entt::entity)> add;
    std::function<void(Scene*, entt::registry&, entt::entity)> remove;
};

class ComponentRegistry
{
public:
    static const std::vector<ComponentEntry>& GetEntries();
    static std::vector<std::string> GetCategories();
};

}
