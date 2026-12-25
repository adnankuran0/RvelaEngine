#include "rvelapch.h"
#include "TransformSystem.h"
#include "Scene/Scene.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/SkeletalMeshRendererComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include "Physics/PhysicsSystem.h"
#include "Core/Time.h"
#include "Scene/Components/SkeletalMeshComponent.h"
#include "Scene/Components/DecalComponent.h"

using namespace rv;



void TransformSystem::Update()
{
    if (m_Scene.GetState() == SceneState::PLAY)
        InterpolatePhysicsBodies();

    UpdateNodeRecursive(m_Scene.GetRootEntity(), glm::mat4(1.0f), false);
}

void TransformSystem::UpdateWithAlpha(float alpha)
{
    InterpolateRigidbodies(alpha);
    InterpolateCharacterBodies(alpha);
    UpdateNodeRecursive(m_Scene.GetRootEntity(), glm::mat4(1.0f), false);
}

void rv::TransformSystem::InterpolatePhysicsBodies()
{
    float alpha = Time::GetInterpolationAlpha();
    InterpolateRigidbodies(alpha);
    InterpolateCharacterBodies(alpha);
}

void rv::TransformSystem::InterpolateRigidbodies(float alpha)
{
    auto rbView = m_Scene.GetRegistry().view<TransformComponent, RigidbodyComponent, SceneTreeComponent>();
    for (auto e : rbView)
    {
        auto& rb = m_Scene.GetComponent<RigidbodyComponent>(e);
        if (!rb.interpolationReady || rb.bodyType == Physics::MotionType::STATIC) continue;

        auto& transform = m_Scene.GetComponent<TransformComponent>(e);
        auto& node = m_Scene.GetComponent<SceneTreeComponent>(e);

        glm::vec3 worldPos = glm::mix(rb.previousPosition, rb.currentPosition, alpha);
        glm::quat worldRot = glm::slerp(rb.previousRotation, rb.currentRotation, alpha);

        if (node.parent == entt::null || node.parent == m_Scene.GetRootEntity())
        {
            transform.SetPosition(worldPos);
            transform.SetRotation(worldRot);
        }
        else
        {
            auto& parentTransform = m_Scene.GetComponent<TransformComponent>(node.parent);
            glm::mat4 invParentWorld = glm::inverse(parentTransform.GetWorldMatrix());
            transform.SetPosition(glm::vec3(invParentWorld * glm::vec4(worldPos, 1.0f)));
            transform.SetRotation(glm::inverse(parentTransform.GetWorldRotation()) * worldRot);
        }
    }
}

void rv::TransformSystem::InterpolateCharacterBodies(float alpha)
{
    auto cbView = m_Scene.GetRegistry().view<TransformComponent, CharacterBodyComponent>();
    for (auto e : cbView)
    {
        auto& cb = m_Scene.GetComponent<CharacterBodyComponent>(e);
        if (!cb.interpolationReady || !cb.character) continue;

        auto& transform = m_Scene.GetComponent<TransformComponent>(e);
        transform.SetPosition(glm::mix(cb.previousPosition, cb.currentPosition, alpha));
        transform.SetRotation(glm::slerp(cb.previousRotation, cb.currentRotation, alpha));
    }
}

void TransformSystem::UpdateNodeRecursive(entt::entity e, const glm::mat4& parentWorldMatrix, bool parentDirty)
{
    auto& transform = m_Scene.GetComponent<TransformComponent>(e);

    bool isDirty = transform.IsDirty() || parentDirty;

    glm::mat4 worldMatrix;
    if (isDirty) {
        worldMatrix = parentWorldMatrix * transform.GetLocalMatrix();
        transform.SetWorldMatrix(worldMatrix);
    }
    else {
        worldMatrix = transform.GetWorldMatrix();
    }

    if (isDirty && m_Scene.HasComponent<MeshRendererComponent>(e)) {
        auto& meshRenderer = m_Scene.GetComponent<MeshRendererComponent>(e);
        meshRenderer.worldAABB = meshRenderer.localAABB.CalculateWorldAABB(worldMatrix);
    }

    if (isDirty && m_Scene.HasComponent<DecalComponent>(e)) {
        auto& decal = m_Scene.GetComponent<DecalComponent>(e);
        decal.worldAABB = decal.localAABB.CalculateWorldAABB(worldMatrix);
    }

    if (m_Scene.HasComponent<SkeletalMeshRendererComponent>(e)) {
        auto& meshRenderer = m_Scene.GetComponent<SkeletalMeshRendererComponent>(e);

        entt::entity skelEntity = FindSkeletonEntity(e);

        if (skelEntity != entt::null) {
            auto& skel = m_Scene.GetComponent<SkeletonComponent>(skelEntity);
            Ref<SkeletalMeshAsset> meshAsset;
            if (m_Scene.HasComponent<SkeletalMeshComponent>(e))
            {
                meshAsset = m_Scene.GetComponent<SkeletalMeshComponent>(e).GetMesh();
            }

            if (meshAsset && !skel.skinningPalette.empty()) {
                AABB animatedAABB = meshAsset->CalculateAnimatedAABB(skel.skinningPalette);
                auto& skelTransform = m_Scene.GetComponent<TransformComponent>(skelEntity);
                meshRenderer.worldAABB = animatedAABB.CalculateWorldAABB(skelTransform.GetWorldMatrix());
            }
            else {
                meshRenderer.worldAABB = meshRenderer.localAABB.CalculateWorldAABB(worldMatrix);
            }
        }
        else {
            meshRenderer.worldAABB = meshRenderer.localAABB.CalculateWorldAABB(worldMatrix);
        }
    }

    auto& sceneTree = m_Scene.GetComponent<SceneTreeComponent>(e);
    for (auto child : sceneTree.children) {
        if (m_Scene.GetRegistry().valid(child))
            UpdateNodeRecursive(child, worldMatrix, isDirty);
    }
}

entt::entity TransformSystem::FindSkeletonEntity(entt::entity e)
{
    auto& reg = m_Scene.GetRegistry();
    entt::entity current = e;

    while (reg.valid(current))
    {
        if (reg.any_of<SkeletonComponent>(current))
            return current;

        if (!reg.any_of<SceneTreeComponent>(current))
            break;

        current = reg.get<SceneTreeComponent>(current).parent;
    }

    return entt::null;
}

glm::mat4 TransformSystem::ComputeWorldMatrix(entt::entity e) const
{
    auto& reg = m_Scene.GetRegistry();
    if (e == entt::null || !reg.valid(e) || !m_Scene.HasComponent<TransformComponent>(e))
        return glm::mat4(1.0f);

    const auto& transform = m_Scene.GetComponent<TransformComponent>(e);
    glm::mat4 parentWorld(1.0f);
    if (m_Scene.HasComponent<SceneTreeComponent>(e))
    {
        entt::entity parent = m_Scene.GetComponent<SceneTreeComponent>(e).parent;
        if (parent != entt::null && reg.valid(parent))
            parentWorld = ComputeWorldMatrix(parent);
    }

    return parentWorld * transform.GetLocalMatrix();
}

void TransformSystem::SetParent(entt::entity child, entt::entity parent)
{
    auto& reg = m_Scene.GetRegistry();
    if (child == entt::null || !reg.valid(child)) return;
    if (child == parent) return;

    if (!m_Scene.HasComponent<SceneTreeComponent>(child))
        m_Scene.AddComponent<SceneTreeComponent>(child);

    auto& childNode = m_Scene.GetComponent<SceneTreeComponent>(child);
    if (childNode.parent == parent) return;

    if (parent != entt::null)
    {
        entt::entity curr = parent;
        while (curr != entt::null && reg.valid(curr))
        {
            if (curr == child)
            {
                return;
            }
            if (!m_Scene.HasComponent<SceneTreeComponent>(curr))
                break;
            curr = m_Scene.GetComponent<SceneTreeComponent>(curr).parent;
        }
    }

    if (parent != entt::null && !m_Scene.HasComponent<SceneTreeComponent>(parent))
        m_Scene.AddComponent<SceneTreeComponent>(parent);

    glm::mat4 childWorldMatrix = ComputeWorldMatrix(child);

    if (childNode.parent != entt::null && reg.valid(childNode.parent))
    {
        auto& oldParentNode = m_Scene.GetComponent<SceneTreeComponent>(childNode.parent);
        std::erase(oldParentNode.children, child);
        m_Scene.GetComponent<TransformComponent>(childNode.parent).SetDirty();
    }

    childNode.parent = parent;
    childNode.parentUUID = (parent != entt::null) ? m_Scene.GetComponent<UUIDComponent>(parent).uuid : 0;

    if (parent != entt::null)
    {
        auto& parentNode = m_Scene.GetComponent<SceneTreeComponent>(parent);
        if (std::find(parentNode.children.begin(), parentNode.children.end(), child) == parentNode.children.end())
            parentNode.children.push_back(child);

        glm::mat4 parentWorldMatrix = ComputeWorldMatrix(parent);
        glm::mat4 parentInverse = glm::inverse(parentWorldMatrix);

        glm::mat4 localMatrix = parentInverse * childWorldMatrix;

        glm::vec3 scale, translation, skew;
        glm::quat rotation;
        glm::vec4 perspective;
        glm::decompose(localMatrix, scale, rotation, translation, skew, perspective);

        auto& childTransform = m_Scene.GetComponent<TransformComponent>(child);
        childTransform.SetPosition(translation);
        childTransform.SetRotation(rotation);
        childTransform.SetScale(scale);
        childTransform.SetDirty();

        UpdateNodeRecursive(child, parentWorldMatrix, true);
    }
    else
    {
        glm::vec3 scale, euler, position;
        math::DecomposeToEulerAngles(childWorldMatrix, scale, euler, position);

        auto& childTransform = m_Scene.GetComponent<TransformComponent>(child);
        childTransform.SetPosition(position);
        childTransform.SetRotation(glm::quat(glm::radians(euler)));
        childTransform.SetScale(scale);
        childTransform.SetDirty();

        UpdateNodeRecursive(child, glm::mat4(1.0f), true);
    }
}

void TransformSystem::SetParentKeepLocal(entt::entity child, entt::entity parent)
{
    auto& reg = m_Scene.GetRegistry();
    if (child == entt::null || !reg.valid(child)) return;
    if (child == parent) return;

    auto& childTree = m_Scene.GetComponent<SceneTreeComponent>(child);

    if (childTree.parent != entt::null && reg.valid(childTree.parent))
    {
        auto& oldParentTree = m_Scene.GetComponent<SceneTreeComponent>(childTree.parent);
        std::erase(oldParentTree.children, child);
    }

    childTree.parent = parent;
    childTree.parentUUID = (parent != entt::null && reg.valid(parent))
        ? m_Scene.GetComponent<UUIDComponent>(parent).uuid
        : 0;

    if (parent != entt::null && reg.valid(parent))
    {
        auto& parentTree = m_Scene.GetComponent<SceneTreeComponent>(parent);
        if (std::find(parentTree.children.begin(), parentTree.children.end(), child) == parentTree.children.end())
            parentTree.children.push_back(child);
    }

    if (m_Scene.HasComponent<TransformComponent>(child))
        m_Scene.GetComponent<TransformComponent>(child).SetDirty();
}

void TransformSystem::RemoveParent(entt::entity child)
{
    SetParent(child, m_Scene.GetRootEntity());
}