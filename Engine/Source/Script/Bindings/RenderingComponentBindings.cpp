#include "rvelapch.h"
#include "sol/sol.hpp"
#include "ComponentBindings.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/SkeletalMeshRendererComponent.h"
#include "Scene/Components/BlendShapeComponent.h"
#include "Scene/Components/MaterialComponent.h"
#include "Scene/Entity.h"
#include "Script/ComponentHandle.h"

using namespace rv;

using MeshRendererHandle = ComponentHandle<MeshRendererComponent>;
using SkeletalMeshRendererHandle = ComponentHandle<SkeletalMeshRendererComponent>;
using BlendShapeHandle = ComponentHandle<BlendShapeComponent>;
using MaterialHandle = ComponentHandle<MaterialComponent>;

void LuaBindings::RegisterRenderingComponents(sol::state& lua)
{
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
}
