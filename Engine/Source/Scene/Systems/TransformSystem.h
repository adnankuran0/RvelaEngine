#pragma once
#include "entt/entt.h"

namespace rv {

class Scene;

class TransformSystem
{
public:
    TransformSystem(Scene& scene) : m_Scene(scene) {}
    void Update();
    void UpdateWithAlpha(float alpha);

    void SetParent(entt::entity child, entt::entity parent);
    void SetParentKeepLocal(entt::entity child, entt::entity parent);
    void RemoveParent(entt::entity child);
    glm::mat4 ComputeWorldMatrix(entt::entity e) const;
private:
    void InterpolatePhysicsBodies();
    void InterpolateRigidbodies(float alpha);
    void InterpolateCharacterBodies(float alpha);
    void UpdateNodeRecursive(entt::entity e, const glm::mat4& parentWorldMatrix, bool parentDirty);
    entt::entity FindSkeletonEntity(entt::entity e);

    Scene& m_Scene;
};

}