#include "rvelapch.h"
#include "sol/sol.hpp"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/DirectionalLightComponent.h"
#include "Scene/Components/PointLightComponent.h"
#include "Scene/Components/SpotLightComponent.h"
#include "ComponentBindings.h"
#include "Scene/Entity.h"
#include "Scene/Systems/TransformSystem.h"
#include "Script/ComponentHandle.h" 

using namespace rv;

using TransformHandle = ComponentHandle<TransformComponent>;
using CameraHandle = ComponentHandle<CameraComponent>;
using DirectionalLightHandle = ComponentHandle<DirectionalLightComponent>;
using PointLightHandle = ComponentHandle<PointLightComponent>;
using SpotLightHandle = ComponentHandle<SpotLightComponent>;

void LuaBindings::RegisterComponents(sol::state& lua)
{
    lua.new_usertype<TransformHandle>("TransformComponent",
        "IsValid", &TransformHandle::IsValid,
        "position", sol::property(
            [](TransformHandle& h) { return h.Get() ? h.Get()->GetPosition() : glm::vec3(0.0f); },
            [](TransformHandle& h, const glm::vec3& pos) { if (auto* c = h.Get()) c->SetPosition(pos); }
        ),
        "worldPosition", sol::property([](TransformHandle& h) { return h.Get() ? h.Get()->GetWorldPosition() : glm::vec3(0.0f); }),
        "rotation", sol::property(
            [](TransformHandle& h) { return h.Get() ? h.Get()->GetRotation() : glm::quat(); },
            [](TransformHandle& h, const glm::quat& rot) { if (auto* c = h.Get()) c->SetRotation(rot); }
        ),
        "worldRotation", sol::property([](TransformHandle& h) { return h.Get() ? h.Get()->GetWorldRotation() : glm::quat(); }),
        "eulerRotation", sol::property(
            [](TransformHandle& h) { return h.Get() ? h.Get()->GetEulerRotation() : glm::vec3(0.0f); },
            [](TransformHandle& h, const glm::vec3& euler) { if (auto* c = h.Get()) c->SetEulerRotation(euler); }
        ),
        "scale", sol::property(
            [](TransformHandle& h) { return h.Get() ? h.Get()->GetScale() : glm::vec3(1.0f); },
            [](TransformHandle& h, const glm::vec3& scl) { if (auto* c = h.Get()) c->SetScale(scl); }
        ),
        "worldScale", sol::property([](TransformHandle& h) { return h.Get() ? h.Get()->GetWorldScale() : glm::vec3(1.0f); }),
        "forward", sol::property([](TransformHandle& h) { return h.Get() ? h.Get()->GetForward() : glm::vec3(0.0f); }),
        "up", sol::property([](TransformHandle& h) { return h.Get() ? h.Get()->GetUp() : glm::vec3(0.0f); }),
        "right", sol::property([](TransformHandle& h) { return h.Get() ? h.Get()->GetRight() : glm::vec3(0.0f); }),

        "Rotate", [](TransformHandle& h, float angleDeg, const glm::vec3& axis) { if (auto* c = h.Get()) c->Rotate(angleDeg, axis); },
        "Translate", [](TransformHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->Translate(v); },
        "LookAt", [](TransformHandle& h, const glm::vec3& p, const glm::vec3& up) {
            if (auto* c = h.Get()) {
                if (auto* scene = h.entity.GetScene()) {
                    c->SetWorldMatrix(scene->GetTransformSystem().ComputeWorldMatrix(h.entity.GetHandle()));
                }
                c->LookAt(p, up);
            }
        }
    );

    lua.new_usertype<CameraHandle>("CameraComponent",
        "IsValid", &CameraHandle::IsValid,
        "fov", sol::property(
            [](CameraHandle& h) { return h.Get() ? (double)h.Get()->GetFOV() : 0.0; },
            [](CameraHandle& h, float fov) { if (auto* c = h.Get()) c->SetFOV(fov); }
        )
    );

    lua.new_usertype<DirectionalLightHandle>("DirectionalLightComponent",
        "IsValid", &DirectionalLightHandle::IsValid,
        "color", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->color : glm::vec3(0.0f); },
            [](DirectionalLightHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->color = v; }
        ),
        "intensity", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->intensity : 0.0f; },
            [](DirectionalLightHandle& h, float v) { if (auto* c = h.Get()) c->intensity = v; }
        ),
        "shadowBias", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->shadowBias : 0.0f; },
            [](DirectionalLightHandle& h, float v) { if (auto* c = h.Get()) c->shadowBias = v; }
        ),
        "blurRadius", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->blurRadius : 0.0f; },
            [](DirectionalLightHandle& h, float v) { if (auto* c = h.Get()) c->blurRadius = v; }
        ),
        "castShadows", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->castShadows : false; },
            [](DirectionalLightHandle& h, bool v) { if (auto* c = h.Get()) c->castShadows = v; }
        ),
        "contactShadows", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->contactShadows : false; },
            [](DirectionalLightHandle& h, bool v) { if (auto* c = h.Get()) c->contactShadows = v; }
        ),
        "reverseCullFace", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->reverseCullFace : false; },
            [](DirectionalLightHandle& h, bool v) { if (auto* c = h.Get()) c->reverseCullFace = v; }
        ),
        "staticShadow", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->staticShadow : false; },
            [](DirectionalLightHandle& h, bool v) { if (auto* c = h.Get()) { c->staticShadow = v; c->shadowDirty = true; } }
        ),
        "shadowDirty", sol::property(
            [](DirectionalLightHandle& h) { return h.Get() ? h.Get()->shadowDirty : false; },
            [](DirectionalLightHandle& h, bool v) { if (auto* c = h.Get()) c->shadowDirty = v; }
        )
    );

    lua.new_usertype<PointLightHandle>("PointLightComponent",
        "IsValid", &PointLightHandle::IsValid,
        "color", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->color : glm::vec3(0.0f); },
            [](PointLightHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->color = v; }
        ),
        "intensity", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->intensity : 0.0f; },
            [](PointLightHandle& h, float v) { if (auto* c = h.Get()) c->intensity = v; }
        ),
        "radius", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->radius : 0.0f; },
            [](PointLightHandle& h, float v) { if (auto* c = h.Get()) c->radius = v; }
        ),
        "falloff", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->falloff : 0.0f; },
            [](PointLightHandle& h, float v) { if (auto* c = h.Get()) c->falloff = v; }
        ),
        "castShadows", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->castShadows : false; },
            [](PointLightHandle& h, bool v) { if (auto* c = h.Get()) c->castShadows = v; }
        ),
        "reverseCullFace", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->reverseCullFace : false; },
            [](PointLightHandle& h, bool v) { if (auto* c = h.Get()) c->reverseCullFace = v; }
        ),
        "shadowBias", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->shadowBias : 0.0f; },
            [](PointLightHandle& h, float v) { if (auto* c = h.Get()) c->shadowBias = v; }
        ),
        "blurRadius", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->blurRadius : 0.0f; },
            [](PointLightHandle& h, float v) { if (auto* c = h.Get()) c->blurRadius = v; }
        ),
        "staticShadow", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->staticShadow : false; },
            [](PointLightHandle& h, bool v) { if (auto* c = h.Get()) { c->staticShadow = v; c->shadowDirty = true; } }
        ),
        "shadowDirty", sol::property(
            [](PointLightHandle& h) { return h.Get() ? h.Get()->shadowDirty : false; },
            [](PointLightHandle& h, bool v) { if (auto* c = h.Get()) c->shadowDirty = v; }
        )
    );

    lua.new_usertype<SpotLightHandle>("SpotLightComponent",
        "IsValid", &SpotLightHandle::IsValid,
        "color", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->color : glm::vec3(0.0f); },
            [](SpotLightHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->color = v; }
        ),
        "intensity", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->intensity : 0.0f; },
            [](SpotLightHandle& h, float v) { if (auto* c = h.Get()) c->intensity = v; }
        ),
        "radius", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->radius : 0.0f; },
            [](SpotLightHandle& h, float v) { if (auto* c = h.Get()) c->radius = v; }
        ),
        "innerAngle", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->innerAngle : 0.0f; },
            [](SpotLightHandle& h, float v) {
                if (auto* c = h.Get()) {
                    c->innerAngle = v;
                    c->UpdateCutoffs();
                }
            }
        ),
        "outerAngle", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->outerAngle : 0.0f; },
            [](SpotLightHandle& h, float v) {
                if (auto* c = h.Get()) {
                    c->outerAngle = v;
                    c->UpdateCutoffs();
                }
            }
        ),
        "castShadows", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->castShadows : false; },
            [](SpotLightHandle& h, bool v) { if (auto* c = h.Get()) c->castShadows = v; }
        ),
        "reverseCullFace", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->reverseCullFace : false; },
            [](SpotLightHandle& h, bool v) { if (auto* c = h.Get()) c->reverseCullFace = v; }
        ),
        "shadowBias", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->shadowBias : 0.0f; },
            [](SpotLightHandle& h, float v) { if (auto* c = h.Get()) c->shadowBias = v; }
        ),
        "blurRadius", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->blurRadius : 0.0f; },
            [](SpotLightHandle& h, float v) { if (auto* c = h.Get()) c->blurRadius = v; }
        ),
        "staticShadow", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->staticShadow : false; },
            [](SpotLightHandle& h, bool v) { if (auto* c = h.Get()) { c->staticShadow = v; c->shadowDirty = true; } }
        ),
        "shadowDirty", sol::property(
            [](SpotLightHandle& h) { return h.Get() ? h.Get()->shadowDirty : false; },
            [](SpotLightHandle& h, bool v) { if (auto* c = h.Get()) c->shadowDirty = v; }
        )
    );

    RegisterRenderingComponents(lua);
    RegisterEffectsComponents(lua);
    RegisterTerrainComponents(lua);
}
