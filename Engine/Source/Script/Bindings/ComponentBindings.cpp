#include "rvelapch.h"
#include "sol/sol.hpp"
#include "Scene/Components.h"
#include "Scene/Components/DecalComponent.h"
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
using MeshRendererHandle = ComponentHandle<MeshRendererComponent>;
using SkeletalMeshRendererHandle = ComponentHandle<SkeletalMeshRendererComponent>;
using BlendShapeHandle = ComponentHandle<BlendShapeComponent>;
using MaterialHandle = ComponentHandle<MaterialComponent>;
using DecalHandle = ComponentHandle<DecalComponent>;
using ParticleEmitterHandle = ComponentHandle<ParticleEmitterComponent>;
using TerrainHandle = ComponentHandle<TerrainComponent>;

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

    lua.new_usertype<MeshRendererHandle>("MeshRendererComponent",
        "IsValid", &MeshRendererHandle::IsValid,
        "castShadow", sol::property(
            [](MeshRendererHandle& h) { return h.Get() ? h.Get()->IsCastShadow() : false; },
            [](MeshRendererHandle& h, bool v) { if (auto* c = h.Get()) c->SetCastShadow(v); }
        ),
        "enableAutoLOD", sol::property(
            [](MeshRendererHandle& h) { return h.Get() ? h.Get()->IsAutoLODEnabled() : false; },
            [](MeshRendererHandle& h, bool v) { if (auto* c = h.Get()) c->SetAutoLODEnabled(v); }
        ),
        "lodBias", sol::property(
            [](MeshRendererHandle& h) { return h.Get() ? h.Get()->GetLODBias() : 1.0f; },
            [](MeshRendererHandle& h, float v) { if (auto* c = h.Get()) c->SetLODBias(v); }
        ),
        "currentLOD", sol::property(
            [](MeshRendererHandle& h) { return h.Get() ? h.Get()->GetCurrentLOD() : 0u; }
        )
    );

    lua.new_usertype<SkeletalMeshRendererHandle>("SkeletalMeshRendererComponent",
        "IsValid", &SkeletalMeshRendererHandle::IsValid,
        "castShadow", sol::property(
            [](SkeletalMeshRendererHandle& h) { return h.Get() ? h.Get()->IsCastShadow() : false; },
            [](SkeletalMeshRendererHandle& h, bool v) { if (auto* c = h.Get()) c->SetCastShadow(v); }
        )
    );

    lua.new_usertype<BlendShapeHandle>("BlendShapeComponent",
        "IsValid", &BlendShapeHandle::IsValid,
        "SetWeight", [](BlendShapeHandle& h, const std::string& name, float weight) {
            if (auto* c = h.Get()) c->SetWeight(name, weight);
        },
        "GetWeight", [](BlendShapeHandle& h, const std::string& name) -> float {
            return h.Get() ? h.Get()->GetWeight(name) : 0.0f;
        },
        "HasShape", [](BlendShapeHandle& h, const std::string& name) -> bool {
            return h.Get() ? h.Get()->HasShape(name) : false;
        },
        "ResetAll", [](BlendShapeHandle& h) {
            if (auto* c = h.Get()) c->ResetAllWeights();
        },
        "GetNames", [](BlendShapeHandle& h, sol::this_state s) -> sol::table {
            sol::state_view luaView(s);
            sol::table result = luaView.create_table();
            if (auto* c = h.Get())
            {
                int idx = 1;
                for (const auto& entry : c->shapes)
                    result[idx++] = entry.name;
            }
            return result;
        },
        "GetCount", [](BlendShapeHandle& h) -> int {
            return h.Get() ? static_cast<int>(h.Get()->shapes.size()) : 0;
        }
    );

    lua.new_usertype<MaterialHandle>("MaterialComponent",
        "IsValid", &MaterialHandle::IsValid,
        "albedoColor", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetAlbedoColor() : glm::vec4(1.0f); },
            [](MaterialHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->SetAlbedoColor(v); }
        ),
        "emissiveColor", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetEmissiveColor() : glm::vec3(0.0f); },
            [](MaterialHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->SetEmissiveColor(v); }
        ),
        "emissiveIntensity", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetEmissiveIntensity() : 0.0f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetEmissiveIntensity(v); }
        ),
        "metallic", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetMetallic() : 0.0f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetMetallic(v); }
        ),
        "specular", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetSpecular() : 0.0f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetSpecular(v); }
        ),
        "roughness", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetRoughness() : 0.0f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetRoughness(v); }
        ),
        "ao", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetAO() : 0.0f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetAO(v); }
        ),
        "normalScale", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetNormalScale() : 1.0f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetNormalScale(v); }
        ),
        "heightScale", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetHeightScale() : 0.05f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetHeightScale(v); }
        ),
        "invertHeight", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetInvertHeight() : false; },
            [](MaterialHandle& h, bool v) { if (auto* c = h.Get()) c->SetInvertHeight(v); }
        ),
        "uvScale", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetUVScale() : glm::vec2(1.0f); },
            [](MaterialHandle& h, const glm::vec2& v) { if (auto* c = h.Get()) c->SetUVScale(v); }
        ),
        "uvOffset", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetUVOffset() : glm::vec2(0.0f); },
            [](MaterialHandle& h, const glm::vec2& v) { if (auto* c = h.Get()) c->SetUVOffset(v); }
        ),
        "hasOutline", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetHasOutline() : false; },
            [](MaterialHandle& h, bool v) { if (auto* c = h.Get()) c->SetHasOutline(v); }
        ),
        "outlineColor", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetOutlineColor() : glm::vec4(1.0f); },
            [](MaterialHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->SetOutlineColor(v); }
        ),
        "outlineWidth", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetOutlineWidth() : 2.0f; },
            [](MaterialHandle& h, float v) { if (auto* c = h.Get()) c->SetOutlineWidth(v); }
        ),
        "outlineFixedSize", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetOutlineFixedSize() : true; },
            [](MaterialHandle& h, bool v) { if (auto* c = h.Get()) c->SetOutlineFixedSize(v); }
        ),
        "outlineXRay", sol::property(
            [](MaterialHandle& h) { return h.Get() ? h.Get()->GetOutlineXRay() : false; },
            [](MaterialHandle& h, bool v) { if (auto* c = h.Get()) c->SetOutlineXRay(v); }
        ),
        "HasCustomShader", [](MaterialHandle& h) {
            return h.Get() ? h.Get()->HasCustomShader() : false;
        },
        "SetShaderFloat", [](MaterialHandle& h, const std::string& name, float v) {
            if (auto* c = h.Get()) c->SetCustomFloat(name, v);
        },
        "GetShaderFloat", [](MaterialHandle& h, const std::string& name) {
            return h.Get() ? h.Get()->GetCustomFloat(name) : 0.0f;
        },
        "SetShaderInt", [](MaterialHandle& h, const std::string& name, int v) {
            if (auto* c = h.Get()) c->SetCustomInt(name, v);
        },
        "GetShaderInt", [](MaterialHandle& h, const std::string& name) {
            return h.Get() ? h.Get()->GetCustomInt(name) : 0;
        },
        "SetShaderBool", [](MaterialHandle& h, const std::string& name, bool v) {
            if (auto* c = h.Get()) c->SetCustomBool(name, v);
        },
        "GetShaderBool", [](MaterialHandle& h, const std::string& name) {
            return h.Get() ? h.Get()->GetCustomBool(name) : false;
        },
        "SetShaderVec2", [](MaterialHandle& h, const std::string& name, const glm::vec2& v) {
            if (auto* c = h.Get()) c->SetCustomVec2(name, v);
        },
        "GetShaderVec2", [](MaterialHandle& h, const std::string& name) {
            return h.Get() ? h.Get()->GetCustomVec2(name) : glm::vec2(0.0f);
        },
        "SetShaderVec3", [](MaterialHandle& h, const std::string& name, const glm::vec3& v) {
            if (auto* c = h.Get()) c->SetCustomVec3(name, v);
        },
        "GetShaderVec3", [](MaterialHandle& h, const std::string& name) {
            return h.Get() ? h.Get()->GetCustomVec3(name) : glm::vec3(0.0f);
        },
        "SetShaderVec4", [](MaterialHandle& h, const std::string& name, const glm::vec4& v) {
            if (auto* c = h.Get()) c->SetCustomVec4(name, v);
        },
        "GetShaderVec4", [](MaterialHandle& h, const std::string& name) {
            return h.Get() ? h.Get()->GetCustomVec4(name) : glm::vec4(0.0f);
        },
        "SetShaderColor", [](MaterialHandle& h, const std::string& name, const glm::vec4& v) {
            if (auto* c = h.Get()) c->SetCustomColor(name, v);
        },
        "SetShaderParameter", [](MaterialHandle& h, const std::string& name, sol::object val) {
            auto* c = h.Get();
            if (!c) return;

            if (val.is<float>())
            {
                c->SetCustomFloat(name, val.as<float>());
            }
            else if (val.is<int>())
            {
                c->SetCustomInt(name, val.as<int>());
            }
            else if (val.is<bool>())
            {
                c->SetCustomBool(name, val.as<bool>());
            }
            else if (val.is<glm::vec2>())
            {
                c->SetCustomVec2(name, val.as<glm::vec2>());
            }
            else if (val.is<glm::vec3>())
            {
                c->SetCustomVec3(name, val.as<glm::vec3>());
            }
            else if (val.is<glm::vec4>())
            {
                c->SetCustomVec4(name, val.as<glm::vec4>());
            }
        }
    );

    lua.new_enum<ParticleEmitterShape>("ParticleEmitterShape", {
        { "Point", ParticleEmitterShape::Point },
        { "Sphere", ParticleEmitterShape::Sphere },
        { "SphereSurface", ParticleEmitterShape::SphereSurface },
        { "Box", ParticleEmitterShape::Box}
        });

    lua.new_usertype<ParticleEmitterHandle>("ParticleEmitterComponent",
        "IsValid", &ParticleEmitterHandle::IsValid,
        "emitting", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->emitting : false; },
            [](ParticleEmitterHandle& h, bool v) { if (auto* c = h.Get()) c->emitting = v; }
        ),
        "amount", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->amount : 0; },
            [](ParticleEmitterHandle& h, int v) { if (auto* c = h.Get()) c->amount = v; }
        ),
        "lifetime", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->lifetime : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->lifetime = v; }
        ),
        "oneShot", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->oneShot : false; },
            [](ParticleEmitterHandle& h, bool v) { if (auto* c = h.Get()) c->oneShot = v; }
        ),
        "speedScale", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->speedScale : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->speedScale = v; }
        ),
        "explosiveness", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->explosiveness : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->explosiveness = v; }
        ),
        "randomness", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->randomness : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->randomness = v; }
        ),
        "lifetimeRandomness", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->lifetimeRandomness : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->lifetimeRandomness = v; }
        ),
        "localCoords", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->localCoords : false; },
            [](ParticleEmitterHandle& h, bool v) { if (auto* c = h.Get()) c->localCoords = v; }
        ),
        "emitterShape", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->emitterShape : ParticleEmitterShape::Point; },
            [](ParticleEmitterHandle& h, ParticleEmitterShape v) { if (auto* c = h.Get()) c->emitterShape = v; }
        ),
        "shapeDimensions", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->shapeDimensions : glm::vec3(0.0f); },
            [](ParticleEmitterHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->shapeDimensions = v; }
        ),
        "direction", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->direction : glm::vec3(0.0f); },
            [](ParticleEmitterHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->direction = v; }
        ),
        "spread", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->spread : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->spread = v; }
        ),
        "gravity", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->gravity : glm::vec3(0.0f); },
            [](ParticleEmitterHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->gravity = v; }
        ),
        "linearVelocityMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearVelocityMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearVelocityMin = v; }
        ),

        "linearVelocityMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearVelocityMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearVelocityMax = v; }
        ),

        "angularVelocityMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->angularVelocityMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->angularVelocityMin = v; }
        ),

        "angularVelocityMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->angularVelocityMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->angularVelocityMax = v; }
        ),
        "rotationMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->rotationMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->rotationMin = v; }
        ),
        "rotationMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->rotationMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->rotationMax = v; }
        ),
        "linearAccelMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearAccelMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearAccelMin = v; }
        ),

        "linearAccelMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearAccelMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearAccelMax = v; }
        ),
        "dampingMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->dampingMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->dampingMin = v; }
        ),
        "dampingMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->dampingMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->dampingMax = v; }
        ),
        "scaleMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->scaleMin : 1.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->scaleMin = v; }
        ),

        "scaleMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->scaleMax : 1.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->scaleMax = v; }
        ),

        "scaleEnd", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->scaleEnd : 1.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->scaleEnd = v; }
        ),
        "startColor", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->startColor : glm::vec4(1.0f); },
            [](ParticleEmitterHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->startColor = v; }
        ),
        "endColor", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->endColor : glm::vec4(1.0f); },
            [](ParticleEmitterHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->endColor = v; }
        )
    );

    lua.new_usertype<TerrainHandle>("TerrainComponent",
        "IsValid", &TerrainHandle::IsValid,
        "castShadows", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->castShadows : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->castShadows = v; }
        ),
        "receiveShadows", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->receiveShadows : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->receiveShadows = v; }
        ),
        "drawGrass", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->drawGrass : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->drawGrass = v; }
        ),
        "drawTrees", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->drawTrees : false; },
            [](TerrainHandle& h, bool v) { if (auto* c = h.Get()) c->drawTrees = v; }
        ),
        "windDirectionDeg", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->windDirectionDeg : 0.0f; },
            [](TerrainHandle& h, float v) { if (auto* c = h.Get()) c->windDirectionDeg = v; }
        ),
        "globalWindMultiplier", sol::property(
            [](TerrainHandle& h) { return h.Get() ? h.Get()->globalWindMultiplier : 1.0f; },
            [](TerrainHandle& h, float v) { if (auto* c = h.Get()) c->globalWindMultiplier = std::max(0.0f, v); }
        ),
        "GetHeightAt", [](TerrainHandle& h, float worldX, float worldZ) -> float {
            auto* c = h.Get();
            if (!c || !h.entity.HasComponent<TransformComponent>())
                return 0.0f;
            return c->GetHeightAt(h.entity.GetComponent<TransformComponent>(), worldX, worldZ);
        },
        "GetNormalAt", [](TerrainHandle& h, float worldX, float worldZ) -> glm::vec3 {
            auto* c = h.Get();
            if (!c || !h.entity.HasComponent<TransformComponent>())
                return glm::vec3(0.0f, 1.0f, 0.0f);
            return c->GetNormalAt(h.entity.GetComponent<TransformComponent>(), worldX, worldZ);
        },
        "GetDominantLayerAt", [](TerrainHandle& h, float worldX, float worldZ) -> int {
            auto* c = h.Get();
            if (!c || !h.entity.HasComponent<TransformComponent>())
                return 0;
            return c->GetDominantLayerAt(h.entity.GetComponent<TransformComponent>(), worldX, worldZ);
        },
        "GetLayerName", [](TerrainHandle& h, int layerIndex) -> std::string {
            auto* c = h.Get();
            if (!c) return "";
            auto asset = c->GetTerrainAsset();
            if (!asset || layerIndex < 0 || layerIndex >= static_cast<int>(MAX_TERRAIN_LAYERS))
                return "";
            return asset->GetLayer(static_cast<size_t>(layerIndex)).name;
        }
    );

    lua.new_usertype<DecalHandle>("DecalComponent",
        "IsValid", &DecalHandle::IsValid,
        "opacity", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->opacity : 1.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->opacity = v; }
        ),
        "color", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->color : glm::vec4(1.0f); },
            [](DecalHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->color = v; }
        ),
        "angleCutoff", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->angleCutoff : 60.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->angleCutoff = v; }
        ),
        "renderOrder", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->renderOrder : 0; },
            [](DecalHandle& h, int v) { if (auto* c = h.Get()) c->renderOrder = v; }
        ),
        "lit", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->lit : true; },
            [](DecalHandle& h, bool v) { if (auto* c = h.Get()) c->lit = v; }
        ),
        "receiveShadows", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->receiveShadows : true; },
            [](DecalHandle& h, bool v) { if (auto* c = h.Get()) c->receiveShadows = v; }
        ),
        "upperFade", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->upperFade : 0.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->upperFade = v; }
        ),
        "lowerFade", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->lowerFade : 0.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->lowerFade = v; }
        )
    );
}
