#pragma once

#include <vector>
#include <entt/entt.h>

namespace rv {

class Scene;

class SceneHierarchy
{
public:
    explicit SceneHierarchy(Scene& scene) : m_Scene(scene) {}

    void SetParent(entt::entity child, entt::entity parent);
    void SetParentKeepLocal(entt::entity child, entt::entity parent);
    void RemoveParent(entt::entity child);

    entt::entity GetParent(entt::entity entity) const;
    const std::vector<entt::entity>& GetChildren(entt::entity entity) const;
    std::vector<entt::entity> GetRootEntities() const noexcept;

    void MoveChildOrder(entt::entity source, entt::entity target, bool insertBefore);

    bool IsEntityActive(entt::entity entity) const;
    bool IsEntitySelfActive(entt::entity entity) const;
    void SetEntityActive(entt::entity entity, bool active);
    void PropagateActiveState(entt::entity entity, bool parentEffectiveActive);

    bool IsAutoloadEntity(entt::entity entity) const;

private:
    bool ResolveParentEffectiveActive(entt::entity parent) const;

    Scene& m_Scene;
};

}
