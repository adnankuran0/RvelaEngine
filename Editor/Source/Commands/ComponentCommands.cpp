#include "editorpch.h"
#include "ComponentCommands.h"
#include "Scene/Components.h"
#include "Scene/SceneSerializer.h"

namespace rv {

EntitySnapshotCommand::EntitySnapshotCommand(Scene* scene, entt::entity entity, const json& before, const json& after, const std::string& actionName)
    : m_Scene(scene), m_Entity(entity), m_Before(before), m_After(after), m_ActionName(actionName), m_FirstExecute(true)
{
    if (m_Scene && entity != entt::null && m_Scene->GetRegistry().valid(entity) && m_Scene->HasComponent<UUIDComponent>(entity))
        m_UUID = m_Scene->GetComponent<UUIDComponent>(entity).uuid;
}

void EntitySnapshotCommand::SetScene(Scene* scene)
{
    m_Scene = scene;
}

void EntitySnapshotCommand::Execute()
{
    if (m_FirstExecute)
    {
        m_FirstExecute = false;
        return;
    }
    Apply(m_After);
}

void EntitySnapshotCommand::Undo()
{
    Apply(m_Before);
}

std::string EntitySnapshotCommand::GetName() const
{
    return m_ActionName;
}

void EntitySnapshotCommand::ClearOptionalComponents(Scene& scene, entt::entity target)
{
    auto& reg = scene.GetRegistry();
    if (reg.any_of<TagComponent>(target)) reg.remove<TagComponent>(target);
    if (reg.any_of<MaterialComponent>(target)) reg.remove<MaterialComponent>(target);
    if (reg.any_of<MeshRendererComponent>(target)) reg.remove<MeshRendererComponent>(target);
    if (reg.any_of<MeshComponent>(target)) reg.remove<MeshComponent>(target);
    if (reg.any_of<SkeletalMeshRendererComponent>(target)) reg.remove<SkeletalMeshRendererComponent>(target);
    if (reg.any_of<SkeletalMeshComponent>(target)) reg.remove<SkeletalMeshComponent>(target);
    if (reg.any_of<SkeletonComponent>(target)) reg.remove<SkeletonComponent>(target);
    if (reg.any_of<PointLightComponent>(target)) reg.remove<PointLightComponent>(target);
    if (reg.any_of<DirectionalLightComponent>(target)) reg.remove<DirectionalLightComponent>(target);
    if (reg.any_of<SpotLightComponent>(target)) reg.remove<SpotLightComponent>(target);
    if (reg.any_of<CameraComponent>(target)) reg.remove<CameraComponent>(target);
    if (reg.any_of<ScriptComponent>(target)) reg.remove<ScriptComponent>(target);
    if (reg.any_of<RigidbodyComponent>(target)) reg.remove<RigidbodyComponent>(target);
    if (reg.any_of<CharacterBodyComponent>(target)) reg.remove<CharacterBodyComponent>(target);
    if (reg.any_of<PhysicsConstraintComponent>(target)) reg.remove<PhysicsConstraintComponent>(target);
    if (reg.any_of<BoxColliderComponent>(target)) reg.remove<BoxColliderComponent>(target);
    if (reg.any_of<SphereColliderComponent>(target)) reg.remove<SphereColliderComponent>(target);
    if (reg.any_of<CapsuleColliderComponent>(target)) reg.remove<CapsuleColliderComponent>(target);
    if (reg.any_of<CylinderColliderComponent>(target)) reg.remove<CylinderColliderComponent>(target);
    if (reg.any_of<MeshColliderComponent>(target)) reg.remove<MeshColliderComponent>(target);
    if (reg.any_of<ConvexHullColliderComponent>(target)) reg.remove<ConvexHullColliderComponent>(target);
    if (reg.any_of<AudioEmitterComponent>(target)) reg.remove<AudioEmitterComponent>(target);
    if (reg.any_of<ParticleEmitterComponent>(target)) reg.remove<ParticleEmitterComponent>(target);
    if (reg.any_of<DecalComponent>(target)) reg.remove<DecalComponent>(target);
    if (reg.any_of<ReflectionProbeComponent>(target)) reg.remove<ReflectionProbeComponent>(target);
    if (reg.any_of<TerrainComponent>(target)) reg.remove<TerrainComponent>(target);
    if (reg.any_of<TerrainColliderComponent>(target)) reg.remove<TerrainColliderComponent>(target);
    if (reg.any_of<AnimatorComponent>(target)) reg.remove<AnimatorComponent>(target);
    if (reg.any_of<UICanvasComponent>(target)) reg.remove<UICanvasComponent>(target);
    if (reg.any_of<RectTransformComponent>(target)) reg.remove<RectTransformComponent>(target);
    if (reg.any_of<UIImageComponent>(target)) reg.remove<UIImageComponent>(target);
    if (reg.any_of<UITextComponent>(target)) reg.remove<UITextComponent>(target);
    if (reg.any_of<UIButtonComponent>(target)) reg.remove<UIButtonComponent>(target);
    if (reg.any_of<UISliderComponent>(target)) reg.remove<UISliderComponent>(target);
    if (reg.any_of<UIProgressBarComponent>(target)) reg.remove<UIProgressBarComponent>(target);
    if (reg.any_of<UICheckboxComponent>(target)) reg.remove<UICheckboxComponent>(target);
    if (reg.any_of<PrefabComponent>(target)) reg.remove<PrefabComponent>(target);
}

void EntitySnapshotCommand::Apply(const json& snapshot)
{
    if (!m_Scene) return;

    entt::entity target = m_Entity;
    auto& reg = m_Scene->GetRegistry();
    if (target == entt::null || !reg.valid(target) ||
        (m_UUID != 0 && reg.any_of<UUIDComponent>(target) && reg.get<UUIDComponent>(target).uuid != m_UUID))
    {
        auto it = m_Scene->GetUUIDEntityMap().find(m_UUID);
        if (it != m_Scene->GetUUIDEntityMap().end())
            target = it->second;
        else
            target = entt::null;
    }

    if (target != entt::null && reg.valid(target))
    {
        ClearOptionalComponents(*m_Scene, target);
        SceneSerializer::DeserializeEntityComponents(*m_Scene, target, snapshot);
        if (!m_Scene->HasComponent<TagComponent>(target))
            m_Scene->AddComponent<TagComponent>(target, "Entity");
        m_Scene->SetDirty(true);
    }
}

}
