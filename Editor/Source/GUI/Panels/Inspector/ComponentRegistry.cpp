#include "editorpch.h"
#include "ComponentRegistry.h"
#include "InspectorContext.h"
#include "Scene/Components.h"
#include "Scene/Scene.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/BlendShapeComponent.h"
#include "Scene/Components/SpringBoneComponent.h"
#include "Scene/Components/IKComponent.h"
#include "Scene/Components/BoneAttachmentComponent.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/VisibilityRangeComponent.h"
#include "Scene/Components/NavMeshSurfaceComponent.h"
#include "Scene/Components/NavMeshAgentComponent.h"
#include "Scene/Components/NavMeshObstacleComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Commands/CommandHistory.h"
#include "Commands/ComponentCommands.h"
#include <algorithm>

namespace rv {

namespace {

template<typename T>
ComponentEntry MakeEntry(const char* name, const char* category, EditorIcon icon = EditorIcon::Mesh)
{
    ComponentEntry entry;
    entry.name = name;
    entry.category = category;
    entry.icon = icon;
    entry.has = [](const entt::registry& reg, entt::entity e) {
        return reg.any_of<T>(e);
    };
    entry.add = [label = std::string(name)](Scene* scene, entt::registry& reg, entt::entity e) {
        if (reg.any_of<T>(e))
            return;
        reg.emplace<T>(e);
        if constexpr (std::is_same_v<T, UICanvasComponent> ||
                      std::is_same_v<T, UIImageComponent> ||
                      std::is_same_v<T, UITextComponent> ||
                      std::is_same_v<T, UIButtonComponent> ||
                      std::is_same_v<T, UISliderComponent> ||
                      std::is_same_v<T, UIProgressBarComponent> ||
                      std::is_same_v<T, UICheckboxComponent> ||
                      std::is_same_v<T, UIPanelComponent> ||
                      std::is_same_v<T, UILayoutGroupComponent> ||
                      std::is_same_v<T, UITextInputComponent> ||
                      std::is_same_v<T, UIScrollRectComponent> ||
                      std::is_same_v<T, UITabContainerComponent>)
        {
            if (!reg.any_of<RectTransformComponent>(e))
                reg.emplace<RectTransformComponent>(e);
        }
        if (scene)
        {
            auto cmd = std::make_unique<ComponentCommand<T>>(scene, e, ComponentCommand<T>::Action::Add, label);
            CommandHistory::Get().Execute(std::move(cmd));
            scene->SetDirty(true);
        }
    };
    entry.remove = [label = std::string(name)](Scene* scene, entt::registry& reg, entt::entity e) {
        if (!reg.any_of<T>(e))
            return;
        if (scene)
        {
            auto cmd = std::make_unique<ComponentCommand<T>>(scene, e, ComponentCommand<T>::Action::Remove, label);
            CommandHistory::Get().Execute(std::move(cmd));
            scene->SetDirty(true);
        }
        reg.remove<T>(e);
    };
    return entry;
}

} // namespace

const std::vector<ComponentEntry>& ComponentRegistry::GetEntries()
{
    static const std::vector<ComponentEntry> s_Entries = {
        // Physics
        MakeEntry<RigidbodyComponent>("Rigidbody", "Physics", EditorIcon::Mesh),
        MakeEntry<CharacterBodyComponent>("CharacterBody", "Physics", EditorIcon::Mesh),
        MakeEntry<PhysicsConstraintComponent>("Physics Constraint", "Physics", EditorIcon::Mesh),
        MakeEntry<BoxColliderComponent>("Box Collider", "Physics", EditorIcon::Mesh),
        MakeEntry<SphereColliderComponent>("Sphere Collider", "Physics", EditorIcon::Mesh),
        MakeEntry<CapsuleColliderComponent>("Capsule Collider", "Physics", EditorIcon::Mesh),
        MakeEntry<CylinderColliderComponent>("Cylinder Collider", "Physics", EditorIcon::Mesh),
        MakeEntry<MeshColliderComponent>("Mesh Collider", "Physics", EditorIcon::Mesh),
        MakeEntry<ConvexHullColliderComponent>("Convex Hull Collider", "Physics", EditorIcon::Mesh),
        MakeEntry<TerrainColliderComponent>("Terrain Collider", "Physics", EditorIcon::Mesh),

        // UI
        MakeEntry<UICanvasComponent>("UI Canvas", "UI", EditorIcon::Prefab),
        MakeEntry<RectTransformComponent>("Rect Transform", "UI", EditorIcon::Prefab),
        MakeEntry<UIPanelComponent>("UI Panel", "UI", EditorIcon::Prefab),
        MakeEntry<UIImageComponent>("UI Image", "UI", EditorIcon::Texture),
        MakeEntry<UITextComponent>("UI Text", "UI", EditorIcon::Prefab),
        MakeEntry<UIButtonComponent>("UI Button", "UI", EditorIcon::Prefab),
        MakeEntry<UISliderComponent>("UI Slider", "UI", EditorIcon::Prefab),
        MakeEntry<UIProgressBarComponent>("UI Progress Bar", "UI", EditorIcon::Prefab),
        MakeEntry<UICheckboxComponent>("UI Checkbox", "UI", EditorIcon::Prefab),
        MakeEntry<UITextInputComponent>("UI Text Input", "UI", EditorIcon::Prefab),
        MakeEntry<UIScrollRectComponent>("UI Scroll Rect", "UI", EditorIcon::Prefab),
        MakeEntry<UITabContainerComponent>("UI Tab Container", "UI", EditorIcon::Prefab),
        MakeEntry<UILayoutGroupComponent>("UI Layout Group", "UI", EditorIcon::Prefab),

        // Rendering
        MakeEntry<CameraComponent>("Camera", "Rendering", EditorIcon::Camera),
        MakeEntry<MeshComponent>("Mesh", "Rendering", EditorIcon::Mesh),
        MakeEntry<MeshRendererComponent>("Mesh Renderer", "Rendering", EditorIcon::Mesh),
        MakeEntry<MaterialComponent>("Material", "Rendering", EditorIcon::Material),
        MakeEntry<DecalComponent>("Decal", "Rendering", EditorIcon::Texture),
        MakeEntry<TerrainComponent>("Terrain", "Rendering", EditorIcon::Mesh),
        MakeEntry<VisibilityRangeComponent>("Visibility Range", "Rendering", EditorIcon::Mesh),
        MakeEntry<SkeletalMeshComponent>("Skeletal Mesh", "Rendering", EditorIcon::Skinned),
        MakeEntry<SkeletalMeshRendererComponent>("Skeletal Mesh Renderer", "Rendering", EditorIcon::Skinned),

        // Lighting
        MakeEntry<DirectionalLightComponent>("Directional Light", "Lighting", EditorIcon::DirectionalLight),
        MakeEntry<PointLightComponent>("Point Light", "Lighting", EditorIcon::PointLight),
        MakeEntry<SpotLightComponent>("Spot Light", "Lighting", EditorIcon::SpotLight),
        MakeEntry<ReflectionProbeComponent>("Reflection Probe", "Lighting", EditorIcon::Probe),

        // Audio
        MakeEntry<AudioEmitterComponent>("Audio Emitter", "Audio", EditorIcon::AudioEmitter),

        // Animation
        MakeEntry<AnimatorComponent>("Animator", "Animation", EditorIcon::AnimLib),
        MakeEntry<SkeletonComponent>("Skeleton", "Animation", EditorIcon::Skeleton),
        MakeEntry<BlendShapeComponent>("Blend Shape", "Animation", EditorIcon::Skeleton),
        MakeEntry<SpringBoneComponent>("Spring Bone", "Animation", EditorIcon::Skeleton),
        MakeEntry<IKComponent>("IK", "Animation", EditorIcon::Skeleton),
        MakeEntry<BoneAttachmentComponent>("Bone Attachment", "Animation", EditorIcon::Skeleton),

        // Effects
        MakeEntry<ParticleEmitterComponent>("Particle Emitter", "Effects", EditorIcon::ParticleEmitter),

        // Scripts & Logic
        MakeEntry<ScriptComponent>("Script", "Scripts & Logic", EditorIcon::Script),

        // Navigation
        MakeEntry<NavMeshSurfaceComponent>("NavMesh Surface", "Navigation", EditorIcon::Mesh),
        MakeEntry<NavMeshAgentComponent>("NavMesh Agent", "Navigation", EditorIcon::Mesh),
        MakeEntry<NavMeshObstacleComponent>("NavMesh Obstacle", "Navigation", EditorIcon::Mesh),
    };

    return s_Entries;
}

std::vector<std::string> ComponentRegistry::GetCategories()
{
    std::vector<std::string> categories;
    for (const auto& entry : GetEntries())
    {
        if (std::find(categories.begin(), categories.end(), entry.category) == categories.end())
            categories.push_back(entry.category);
    }
    return categories;
}

}
