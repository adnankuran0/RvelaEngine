#include "rvelapch.h"
#include "SceneAnimationBindings.h"
#include "PropertyBindingRegistry.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/PointLightComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/SkeletalMeshRendererComponent.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/MaterialComponent.h"
#include "Scene/Components/BlendShapeComponent.h"

namespace rv {

void RegisterSceneAnimationBindings()
{
    static bool s_Registered = false;
    if (s_Registered)
        return;
    s_Registered = true;

    auto& registry = Animation::PropertyBindingRegistry::Get();

    registry.Register<glm::vec3>("TransformComponent.position",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<TransformComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<TransformComponent>(e).SetPosition(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<TransformComponent>(e).GetPosition(); }
    );

    registry.Register<glm::quat>("TransformComponent.rotation",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<TransformComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::quat& val) { reg.get<TransformComponent>(e).SetRotation(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<TransformComponent>(e).GetRotation(); }
    );

    registry.Register<glm::vec3>("TransformComponent.scale",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<TransformComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<TransformComponent>(e).SetScale(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<TransformComponent>(e).GetScale(); }
    );

    registry.Register<glm::vec3>("PointLightComponent.color",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<PointLightComponent>(e).color = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).color; }
    );

    registry.Register<float>("PointLightComponent.intensity",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<PointLightComponent>(e).intensity = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).intensity; }
    );

    registry.Register<float>("PointLightComponent.radius",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<PointLightComponent>(e).radius = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).radius; }
    );

    registry.Register<bool>("PointLightComponent.castShadows",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<PointLightComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<PointLightComponent>(e).castShadows = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<PointLightComponent>(e).castShadows; }
    );

    registry.Register<bool>("MeshRendererComponent.castShadows",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MeshRendererComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<MeshRendererComponent>(e).SetCastShadow(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MeshRendererComponent>(e).IsCastShadow(); }
    );

    registry.Register<bool>("SkeletalMeshRendererComponent.castShadows",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<SkeletalMeshRendererComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<SkeletalMeshRendererComponent>(e).SetCastShadow(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<SkeletalMeshRendererComponent>(e).IsCastShadow(); }
    );

    registry.Register<float>("CameraComponent.FOV",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<CameraComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<CameraComponent>(e).SetFOV(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<CameraComponent>(e).GetFOV(); }
    );

    registry.Register<bool>("CameraComponent.isActive",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<CameraComponent>(e); },
        [](entt::registry& reg, entt::entity e, bool val) { reg.get<CameraComponent>(e).isActive = val; },
        [](entt::registry& reg, entt::entity e) { return reg.get<CameraComponent>(e).isActive; }
    );

    registry.Register<glm::vec4>("MaterialComponent.albedoColor",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec4& val) { reg.get<MaterialComponent>(e).SetAlbedoColor(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetAlbedoColor(); }
    );

    registry.Register<glm::vec3>("MaterialComponent.emissiveColor",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, const glm::vec3& val) { reg.get<MaterialComponent>(e).SetEmissiveColor(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetEmissiveColor(); }
    );

    registry.Register<float>("MaterialComponent.metallic",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<MaterialComponent>(e).SetMetallic(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetMetallic(); }
    );

    registry.Register<float>("MaterialComponent.roughness",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<MaterialComponent>(e); },
        [](entt::registry& reg, entt::entity e, float val) { reg.get<MaterialComponent>(e).SetRoughness(val); },
        [](entt::registry& reg, entt::entity e) { return reg.get<MaterialComponent>(e).GetRoughness(); }
    );

    registry.RegisterPrefix<float>("BlendShapeComponent.",
        [](entt::registry& reg, entt::entity e) { return reg.any_of<BlendShapeComponent>(e); },
        [](entt::registry& reg, entt::entity e, const std::string& shapeName, float val) {
            reg.get<BlendShapeComponent>(e).SetWeight(shapeName, val);
        },
        [](entt::registry& reg, entt::entity e, const std::string& shapeName) {
            return reg.get<BlendShapeComponent>(e).GetWeight(shapeName);
        }
    );
}

}
