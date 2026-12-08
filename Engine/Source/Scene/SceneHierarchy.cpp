#include "rvelapch.h"
#include "SceneHierarchy.h"
#include "Scene.h"
#include "Systems/TransformSystem.h"
#include "Script/ScriptSystem.h"
#include "Components/SceneTreeComponent.h"
#include "Components/UUIDComponent.h"
#include "Components/AutoloadComponent.h"

namespace rv {

bool SceneHierarchy::ResolveParentEffectiveActive(entt::entity parent) const
{
    auto& registry = m_Scene.GetRegistry();
    if (parent != entt::null && parent != m_Scene.GetRootEntity() && registry.valid(parent))
    {
        if (const auto* parentTree = registry.try_get<SceneTreeComponent>(parent))
            return parentTree->isEffectiveActive;
    }
    return true;
}

void SceneHierarchy::SetParent(entt::entity child, entt::entity parent)
{
    m_Scene.SetDirty(true);
    m_Scene.GetTransformSystem().SetParent(child, parent);
    PropagateActiveState(child, ResolveParentEffectiveActive(parent));
}

void SceneHierarchy::SetParentKeepLocal(entt::entity child, entt::entity parent)
{
    m_Scene.SetDirty(true);
    m_Scene.GetTransformSystem().SetParentKeepLocal(child, parent);
    PropagateActiveState(child, ResolveParentEffectiveActive(parent));
}

void SceneHierarchy::RemoveParent(entt::entity child)
{
    m_Scene.SetDirty(true);
    m_Scene.GetTransformSystem().RemoveParent(child);
    PropagateActiveState(child, true);
}

entt::entity SceneHierarchy::GetParent(entt::entity entity) const
{
    auto& registry = m_Scene.GetRegistry();
    if (entity != entt::null && registry.valid(entity))
    {
        if (const auto* tree = registry.try_get<SceneTreeComponent>(entity))
            return tree->parent;
    }
    return entt::null;
}

const std::vector<entt::entity>& SceneHierarchy::GetChildren(entt::entity entity) const
{
    return m_Scene.GetRegistry().get<SceneTreeComponent>(entity).children;
}

std::vector<entt::entity> SceneHierarchy::GetRootEntities() const noexcept
{
    std::vector<entt::entity> roots;
    auto view = m_Scene.GetRegistry().view<SceneTreeComponent>();
    for (auto e : view)
    {
        if (view.get<SceneTreeComponent>(e).parent == entt::null)
            roots.push_back(e);
    }
    return roots;
}

void SceneHierarchy::MoveChildOrder(entt::entity source, entt::entity target, bool insertBefore)
{
    auto& registry = m_Scene.GetRegistry();
    if (source == entt::null || target == entt::null || source == target)
        return;
    if (!registry.valid(source) || !registry.valid(target))
        return;

    m_Scene.SetDirty(true);

    auto& sourceTree = registry.get<SceneTreeComponent>(source);
    auto& targetTree = registry.get<SceneTreeComponent>(target);

    entt::entity targetParent = targetTree.parent != entt::null ? targetTree.parent : m_Scene.GetRootEntity();
    if (sourceTree.parent != targetParent)
        SetParent(source, targetParent);

    auto& parentTree = registry.get<SceneTreeComponent>(targetParent);
    auto& children = parentTree.children;

    std::erase(children, source);

    auto it = std::find(children.begin(), children.end(), target);
    if (it != children.end())
    {
        size_t index = static_cast<size_t>(std::distance(children.begin(), it));
        if (!insertBefore)
            index++;

        if (index >= children.size())
            children.push_back(source);
        else
            children.insert(children.begin() + index, source);
    }
    else
    {
        children.push_back(source);
    }
}

bool SceneHierarchy::IsEntitySelfActive(entt::entity entity) const
{
    auto& registry = m_Scene.GetRegistry();
    if (entity == entt::null || !registry.valid(entity))
        return false;

    if (const auto* tree = registry.try_get<SceneTreeComponent>(entity))
        return tree->isSelfActive;

    return true;
}

bool SceneHierarchy::IsEntityActive(entt::entity entity) const
{
    auto& registry = m_Scene.GetRegistry();
    if (entity == entt::null || !registry.valid(entity))
        return false;

    if (const auto* tree = registry.try_get<SceneTreeComponent>(entity))
        return tree->isEffectiveActive;

    return true;
}

void SceneHierarchy::PropagateActiveState(entt::entity entity, bool parentEffectiveActive)
{
    auto& registry = m_Scene.GetRegistry();
    if (entity == entt::null || !registry.valid(entity))
        return;

    auto* tree = registry.try_get<SceneTreeComponent>(entity);
    if (!tree)
        return;

    bool oldEffective = tree->isEffectiveActive;
    bool newEffective = (entity == m_Scene.GetRootEntity()) ? true : (parentEffectiveActive && tree->isSelfActive);
    tree->isEffectiveActive = newEffective;

    if (oldEffective != newEffective)
        m_Scene.GetScriptSystem().OnEntityActivationChanged(entity, newEffective);

    for (entt::entity child : tree->children)
    {
        if (registry.valid(child))
            PropagateActiveState(child, newEffective);
    }
}

void SceneHierarchy::SetEntityActive(entt::entity entity, bool active)
{
    auto& registry = m_Scene.GetRegistry();
    if (entity == entt::null || !registry.valid(entity))
        return;

    auto* tree = registry.try_get<SceneTreeComponent>(entity);
    if (!tree || tree->isSelfActive == active)
        return;

    tree->isSelfActive = active;
    m_Scene.SetDirty(true);

    PropagateActiveState(entity, ResolveParentEffectiveActive(tree->parent));
}

bool SceneHierarchy::IsAutoloadEntity(entt::entity entity) const
{
    auto& registry = m_Scene.GetRegistry();
    entt::entity cur = entity;
    while (cur != entt::null && registry.valid(cur) && cur != m_Scene.GetRootEntity())
    {
        if (registry.any_of<AutoloadComponent>(cur))
            return true;
        cur = GetParent(cur);
    }
    return false;
}

}
