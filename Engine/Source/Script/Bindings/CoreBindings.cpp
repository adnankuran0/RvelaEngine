#include "rvelapch.h"
#include "Asset/AssetRegistry.h"
#include "CoreBindings.h"
#include "SceneBindings.h"
#include "sol/sol.hpp"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Components.h"
#include "Script/ScriptSystem.h"
#include "Scene/Components/UIComponents.h"
#include "Scene/Components/ParticleEmitterComponent.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/PhysicsConstraintComponent.h"
#include "Scene/Components/NavMeshSurfaceComponent.h"
#include "Scene/Components/NavMeshAgentComponent.h"
#include "Scene/Components/NavMeshObstacleComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Script/ComponentHandle.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUUID.h"
#include "Core/Time.h"
#include "Core/Engine.h"
#include "Core/ProjectSettings.h"
#include "Core/ProjectManager.h"
#include "Core/Path.h"
#include <vector>
#include <unordered_set>
#include <algorithm>

using namespace rv;

void LuaBindings::RegisterCoreTypes(sol::state& lua)
{
    lua.new_usertype<AssetHandle>("AssetHandle",
        sol::constructors<AssetHandle(), AssetHandle(const std::string&)>(),
        "ToString", &AssetHandle::ToString,
        "IsValid", &AssetHandle::IsValid,
        "IsEmpty", &AssetHandle::IsEmpty,
        sol::meta_function::to_string, &AssetHandle::ToString,
        sol::meta_function::equal_to, &AssetHandle::operator==,
        sol::meta_function::less_than, &AssetHandle::operator<
    );
    lua["AssetHandle"]["FromString"] = &AssetHandle::FromString;
    lua["AssetHandle"]["Invalid"] = &AssetHandle::Invalid;
    lua["AssetUUID"] = lua["AssetHandle"];

    lua["AssetManager"] = lua.create_table();
    lua["AssetManager"]["GetByPath"] = [](const std::string& path) -> AssetHandle {
        return AssetManager::Get().GetRegistry().GetUUID(path);
    };
    lua["AssetManager"]["GetPath"] = [](const AssetHandle& handle) -> std::string {
        return AssetManager::Get().GetRegistry().GetPath(handle).generic_string();
    };
    lua["AssetManager"]["Exists"] = [](const AssetHandle& handle) -> bool {
        return AssetManager::Get().GetRegistry().Exists(handle);
    };
    lua["AssetManager"]["GetHandle"] = [](sol::object obj) -> AssetHandle {
        if (obj.is<AssetHandle>()) {
            return obj.as<AssetHandle>();
        }
        if (obj.is<std::string>()) {
            std::string identifier = obj.as<std::string>();
            if (identifier.length() == 36 && identifier[8] == '-' && identifier[13] == '-' && identifier[18] == '-' && identifier[23] == '-')
            {
                AssetUUID parsed = AssetUUID::FromString(identifier);
                if (parsed.IsValid()) return parsed;
            }
            return AssetManager::Get().GetRegistry().GetUUID(identifier);
        }
        return AssetHandle::Invalid();
    };
    lua["Assets"] = lua["AssetManager"];

    lua.new_usertype<Entity>("Entity",
        "IsValid", &Entity::IsValid,
        "Destroy", [](Entity& self) {
            if (self.GetScene()) {
                self.GetScene()->QueueDestroyEntity(self);
            }
        },
        "name", sol::property(
            &Entity::GetName,
            &Entity::SetName
        ),
        "SetActive", &Entity::SetActive,
        "IsActive", &Entity::IsActive,
        "IsSelfActive", &Entity::IsSelfActive,
        "active", sol::property(&Entity::IsActive, &Entity::SetActive),
        "GetUUID", &Entity::GetUUID,
        "SetParent", [](Entity& self, sol::optional<Entity> parent) {
            if (parent.has_value() && parent.value()) {
                self.SetParent(parent.value());
            }
            else {
                self.SetParent(Entity{ entt::null, nullptr });
            }
        },
        "GetParent", [](Entity& self) -> sol::optional<Entity> {
            Entity parent = self.GetParent();
            if (parent) {
                return parent;
            }
            return sol::nullopt;
        },
        "FindChild", [](Entity& self, const std::string& childName) -> sol::optional<Entity> {
            Entity child = self.FindChild(childName);
            if (child) return child;
            return sol::nullopt;
        },
        "GetScriptType", [](Entity& e) -> std::string {
            if (!e.HasComponent<ScriptComponent>() || !e.GetScene()) return "";
            sol::table luaInst = e.GetScene()->GetScriptSystem().GetScriptInstance(e.GetHandle());
            if (luaInst.valid() && luaInst["className"].valid()) {
                return luaInst["className"];
            }
            return "";
        },
        "HasMethod", [](Entity& e, const std::string& methodName) -> bool {
            if (!e.HasComponent<ScriptComponent>() || !e.GetScene()) return false;
            sol::table luaInst = e.GetScene()->GetScriptSystem().GetScriptInstance(e.GetHandle());
            return luaInst.valid() && luaInst[methodName].valid();
        },
        "CallMethod", [](Entity& e, const std::string& methodName, sol::variadic_args va) -> sol::object {
            if (!e.HasComponent<ScriptComponent>() || !e.GetScene()) return sol::nil;
            sol::table luaInst = e.GetScene()->GetScriptSystem().GetScriptInstance(e.GetHandle());

            if (luaInst.valid() && luaInst[methodName].valid()) {
                sol::protected_function func = luaInst[methodName];

                std::vector<sol::object> args;
                for (auto arg : va) {
                    args.push_back(arg.get<sol::object>());
                }

                sol::protected_function_result result = func(luaInst, sol::as_args(args));

                if (result.valid()) {
                    return result;
                }
                else {
                    sol::error err = result;
                    LOG_ERROR("Lua CallMethod error [{}]: {}", methodName, err.what());
                }
            }
            return sol::nil;
        },
        "ConnectSignal", [](Entity& source, const std::string& signalName, Entity target, const std::string& methodName) -> uint64_t {
            if (!source.GetScene() || target.GetScene() != source.GetScene()) return 0;
            return source.GetScene()->GetScriptSystem().ConnectSignal(
                source.GetHandle(), signalName, target.GetHandle(), methodName);
        },
        "DisconnectSignal", [](Entity& source, uint64_t connectionId) -> bool {
            if (!source.GetScene()) return false;
            return source.GetScene()->GetScriptSystem().DisconnectSignal(source.GetHandle(), connectionId);
        },
        "HasComponent", [&](Entity& e, const std::string& type) {
            if (type == "Transform") return e.HasComponent<TransformComponent>();
            else if (type == "Camera") return e.HasComponent<CameraComponent>();
            else if (type == "DirectionalLight") return e.HasComponent<DirectionalLightComponent>();
            else if (type == "PointLight") return e.HasComponent<PointLightComponent>();
            else if (type == "SpotLight") return e.HasComponent<SpotLightComponent>();
            else if (type == "MeshRenderer") return e.HasComponent<MeshRendererComponent>();
            else if (type == "SkeletalMeshRenderer") return e.HasComponent<SkeletalMeshRendererComponent>();
            else if (type == "BlendShape") return e.HasComponent<BlendShapeComponent>();
            else if (type == "Material") return e.HasComponent<MaterialComponent>();
            else if (type == "Decal") return e.HasComponent<DecalComponent>();
            else if (type == "Rigidbody") return e.HasComponent<RigidbodyComponent>();
            else if (type == "PhysicsConstraint") return e.HasComponent<PhysicsConstraintComponent>();
            else if (type == "NavMeshSurface") return e.HasComponent<NavMeshSurfaceComponent>();
            else if (type == "NavMeshAgent") return e.HasComponent<NavMeshAgentComponent>();
            else if (type == "NavMeshObstacle") return e.HasComponent<NavMeshObstacleComponent>();
            else if (type == "CharacterBody") return e.HasComponent<CharacterBodyComponent>();
            else if (type == "CapsuleCollider") return e.HasComponent<CapsuleColliderComponent>();
            else if (type == "BoxCollider") return e.HasComponent<BoxColliderComponent>();
            else if (type == "SphereCollider") return e.HasComponent<SphereColliderComponent>();
            else if (type == "AudioEmitter") return e.HasComponent<AudioEmitterComponent>();
            else if (type == "Animator") return e.HasComponent<AnimatorComponent>();
            else if (type == "ParticleEmitter") return e.HasComponent<ParticleEmitterComponent>();
            else if (type == "RectTransform") return e.HasComponent<RectTransformComponent>();
            else if (type == "UICanvas") return e.HasComponent<UICanvasComponent>();
            else if (type == "UIImage") return e.HasComponent<UIImageComponent>();
            else if (type == "UIText") return e.HasComponent<UITextComponent>();
            else if (type == "UIButton") return e.HasComponent<UIButtonComponent>();
            else if (type == "UISlider") return e.HasComponent<UISliderComponent>();
            else if (type == "UIProgressBar") return e.HasComponent<UIProgressBarComponent>();
            else if (type == "UICheckbox") return e.HasComponent<UICheckboxComponent>();
            else if (type == "UIPanel") return e.HasComponent<UIPanelComponent>();
            else if (type == "UILayoutGroup") return e.HasComponent<UILayoutGroupComponent>();
            else if (type == "UITextInput") return e.HasComponent<UITextInputComponent>();
            else if (type == "UIScrollRect") return e.HasComponent<UIScrollRectComponent>();
            else if (type == "UITabContainer") return e.HasComponent<UITabContainerComponent>();
            else if (type == "Terrain") return e.HasComponent<TerrainComponent>();
            else if (type == "TerrainCollider") return e.HasComponent<TerrainColliderComponent>();
            return false;
        },
        "GetComponent", [&](Entity& e, const std::string& type) -> sol::object {
            if (type == "Transform") {
                return sol::make_object(lua, ComponentHandle<TransformComponent>{ e });
            }
            else if (type == "Camera") {
                return sol::make_object(lua, ComponentHandle<CameraComponent>{ e });
            }
            else if (type == "DirectionalLight") {
                return sol::make_object(lua, ComponentHandle<DirectionalLightComponent>{ e });
            }
            else if (type == "PointLight") {
                return sol::make_object(lua, ComponentHandle<PointLightComponent>{ e });
            }
            else if (type == "SpotLight") {
                return sol::make_object(lua, ComponentHandle<SpotLightComponent>{ e });
            }
            else if (type == "MeshRenderer") {
                return sol::make_object(lua, ComponentHandle<MeshRendererComponent>{ e });
            }
            else if (type == "SkeletalMeshRenderer") {
                return sol::make_object(lua, ComponentHandle<SkeletalMeshRendererComponent>{ e });
            }
            else if (type == "BlendShape") {
                return sol::make_object(lua, ComponentHandle<BlendShapeComponent>{ e });
            }
            else if (type == "Material") {
                return sol::make_object(lua, ComponentHandle<MaterialComponent>{ e });
            }
            else if (type == "Decal") {
                return sol::make_object(lua, ComponentHandle<DecalComponent>{ e });
            }
            else if (type == "Rigidbody") {
                return sol::make_object(lua, ComponentHandle<RigidbodyComponent>{ e });
            }
            else if (type == "PhysicsConstraint") {
                return sol::make_object(lua, ComponentHandle<PhysicsConstraintComponent>{ e });
            }
            else if (type == "NavMeshSurface") {
                return sol::make_object(lua, ComponentHandle<NavMeshSurfaceComponent>{ e });
            }
            else if (type == "NavMeshAgent") {
                return sol::make_object(lua, ComponentHandle<NavMeshAgentComponent>{ e });
            }
            else if (type == "NavMeshObstacle") {
                return sol::make_object(lua, ComponentHandle<NavMeshObstacleComponent>{ e });
            }
            else if (type == "CharacterBody") {
                return sol::make_object(lua, ComponentHandle<CharacterBodyComponent>{ e });
            }
            else if (type == "CapsuleCollider") {
                return sol::make_object(lua, ComponentHandle<CapsuleColliderComponent>{ e });
            }
            else if (type == "BoxCollider") {
                return sol::make_object(lua, ComponentHandle<BoxColliderComponent>{ e });
            }
            else if (type == "SphereCollider") {
                return sol::make_object(lua, ComponentHandle<SphereColliderComponent>{ e });
            }
            else if (type == "AudioEmitter") {
                return sol::make_object(lua, ComponentHandle<AudioEmitterComponent>{ e });
            }
            else if (type == "Animator") {
                return sol::make_object(lua, ComponentHandle<AnimatorComponent>{ e });
            }
            else if (type == "ParticleEmitter") {
                return sol::make_object(lua, ComponentHandle<ParticleEmitterComponent>{ e });
            }
            else if (type == "RectTransform") {
                return sol::make_object(lua, ComponentHandle<RectTransformComponent>{ e });
            }
            else if (type == "UICanvas") {
                return sol::make_object(lua, ComponentHandle<UICanvasComponent>{ e });
            }
            else if (type == "UIImage") {
                return sol::make_object(lua, ComponentHandle<UIImageComponent>{ e });
            }
            else if (type == "UIText") {
                return sol::make_object(lua, ComponentHandle<UITextComponent>{ e });
            }
            else if (type == "UIButton") {
                return sol::make_object(lua, ComponentHandle<UIButtonComponent>{ e });
            }
            else if (type == "UISlider") {
                return sol::make_object(lua, ComponentHandle<UISliderComponent>{ e });
            }
            else if (type == "UIProgressBar") {
                return sol::make_object(lua, ComponentHandle<UIProgressBarComponent>{ e });
            }
            else if (type == "UICheckbox") {
                return sol::make_object(lua, ComponentHandle<UICheckboxComponent>{ e });
            }
            else if (type == "UIPanel") {
                return sol::make_object(lua, ComponentHandle<UIPanelComponent>{ e });
            }
            else if (type == "UILayoutGroup") {
                return sol::make_object(lua, ComponentHandle<UILayoutGroupComponent>{ e });
            }
            else if (type == "UITextInput") {
                return sol::make_object(lua, ComponentHandle<UITextInputComponent>{ e });
            }
            else if (type == "UIScrollRect") {
                return sol::make_object(lua, ComponentHandle<UIScrollRectComponent>{ e });
            }
            else if (type == "UITabContainer") {
                return sol::make_object(lua, ComponentHandle<UITabContainerComponent>{ e });
            }
            else if (type == "Terrain") {
                return sol::make_object(lua, ComponentHandle<TerrainComponent>{ e });
            }
            return sol::make_object(lua, sol::nil);
        },
        "AddComponent", [&](Entity& e, const std::string& typeName) -> sol::object {
            if (typeName == "PointLight") {
                if (!e.HasComponent<PointLightComponent>()) e.AddComponent<PointLightComponent>();
                return sol::make_object(lua, ComponentHandle<PointLightComponent>{ e });
            }
            else if (typeName == "SpotLight") {
                if (!e.HasComponent<SpotLightComponent>()) e.AddComponent<SpotLightComponent>();
                return sol::make_object(lua, ComponentHandle<SpotLightComponent>{ e });
            }
            else if (typeName == "DirectionalLight") {
                if (!e.HasComponent<DirectionalLightComponent>()) e.AddComponent<DirectionalLightComponent>();
                return sol::make_object(lua, ComponentHandle<DirectionalLightComponent>{ e });
            }
            else if (typeName == "Camera") {
                if (!e.HasComponent<CameraComponent>()) e.AddComponent<CameraComponent>();
                return sol::make_object(lua, ComponentHandle<CameraComponent>{ e });
            }
            else if (typeName == "Rigidbody") {
                if (!e.HasComponent<RigidbodyComponent>()) e.AddComponent<RigidbodyComponent>();
                return sol::make_object(lua, ComponentHandle<RigidbodyComponent>{ e });
            }
            else if (typeName == "PhysicsConstraint") {
                if (!e.HasComponent<PhysicsConstraintComponent>()) e.AddComponent<PhysicsConstraintComponent>();
                return sol::make_object(lua, ComponentHandle<PhysicsConstraintComponent>{ e });
            }
            else if (typeName == "NavMeshSurface") {
                if (!e.HasComponent<NavMeshSurfaceComponent>()) e.AddComponent<NavMeshSurfaceComponent>();
                return sol::make_object(lua, ComponentHandle<NavMeshSurfaceComponent>{ e });
            }
            else if (typeName == "NavMeshAgent") {
                if (!e.HasComponent<NavMeshAgentComponent>()) e.AddComponent<NavMeshAgentComponent>();
                return sol::make_object(lua, ComponentHandle<NavMeshAgentComponent>{ e });
            }
            else if (typeName == "NavMeshObstacle") {
                if (!e.HasComponent<NavMeshObstacleComponent>()) e.AddComponent<NavMeshObstacleComponent>();
                return sol::make_object(lua, ComponentHandle<NavMeshObstacleComponent>{ e });
            }
            else if (typeName == "AudioEmitter") {
                if (!e.HasComponent<AudioEmitterComponent>()) e.AddComponent<AudioEmitterComponent>();
                return sol::make_object(lua, ComponentHandle<AudioEmitterComponent>{ e });
            }
            else if (typeName == "Animator") {
                if (!e.HasComponent<AnimatorComponent>()) e.AddComponent<AnimatorComponent>();
                return sol::make_object(lua, ComponentHandle<AnimatorComponent>{ e });
            }
            else if (typeName == "RectTransform") {
                if (!e.HasComponent<RectTransformComponent>()) e.AddComponent<RectTransformComponent>();
                return sol::make_object(lua, ComponentHandle<RectTransformComponent>{ e });
            }
            else if (typeName == "UICanvas") {
                if (!e.HasComponent<UICanvasComponent>()) e.AddComponent<UICanvasComponent>();
                return sol::make_object(lua, ComponentHandle<UICanvasComponent>{ e });
            }
            else if (typeName == "UIImage") {
                if (!e.HasComponent<UIImageComponent>()) e.AddComponent<UIImageComponent>();
                return sol::make_object(lua, ComponentHandle<UIImageComponent>{ e });
            }
            else if (typeName == "UIText") {
                if (!e.HasComponent<UITextComponent>()) e.AddComponent<UITextComponent>();
                return sol::make_object(lua, ComponentHandle<UITextComponent>{ e });
            }
            else if (typeName == "UIButton") {
                if (!e.HasComponent<UIButtonComponent>()) e.AddComponent<UIButtonComponent>();
                return sol::make_object(lua, ComponentHandle<UIButtonComponent>{ e });
            }
            else if (typeName == "UISlider") {
                if (!e.HasComponent<UISliderComponent>()) e.AddComponent<UISliderComponent>();
                return sol::make_object(lua, ComponentHandle<UISliderComponent>{ e });
            }
            else if (typeName == "UIProgressBar") {
                if (!e.HasComponent<UIProgressBarComponent>()) e.AddComponent<UIProgressBarComponent>();
                return sol::make_object(lua, ComponentHandle<UIProgressBarComponent>{ e });
            }
            else if (typeName == "UICheckbox") {
                if (!e.HasComponent<UICheckboxComponent>()) e.AddComponent<UICheckboxComponent>();
                return sol::make_object(lua, ComponentHandle<UICheckboxComponent>{ e });
            }
            else if (typeName == "UIPanel") {
                if (!e.HasComponent<UIPanelComponent>()) e.AddComponent<UIPanelComponent>();
                return sol::make_object(lua, ComponentHandle<UIPanelComponent>{ e });
            }
            else if (typeName == "UILayoutGroup") {
                if (!e.HasComponent<UILayoutGroupComponent>()) e.AddComponent<UILayoutGroupComponent>();
                return sol::make_object(lua, ComponentHandle<UILayoutGroupComponent>{ e });
            }
            else if (typeName == "UITextInput") {
                if (!e.HasComponent<UITextInputComponent>()) e.AddComponent<UITextInputComponent>();
                return sol::make_object(lua, ComponentHandle<UITextInputComponent>{ e });
            }
            else if (typeName == "UIScrollRect") {
                if (!e.HasComponent<UIScrollRectComponent>()) e.AddComponent<UIScrollRectComponent>();
                return sol::make_object(lua, ComponentHandle<UIScrollRectComponent>{ e });
            }
            else if (typeName == "UITabContainer") {
                if (!e.HasComponent<UITabContainerComponent>()) e.AddComponent<UITabContainerComponent>();
                return sol::make_object(lua, ComponentHandle<UITabContainerComponent>{ e });
            }
            else if (typeName == "Terrain") {
                if (!e.HasComponent<TerrainComponent>()) e.AddComponent<TerrainComponent>();
                return sol::make_object(lua, ComponentHandle<TerrainComponent>{ e });
            }
            else if (typeName == "Decal") {
                if (!e.HasComponent<DecalComponent>()) e.AddComponent<DecalComponent>();
                return sol::make_object(lua, ComponentHandle<DecalComponent>{ e });
            }
            return sol::nil;
        }
    );

    auto timeTable = lua.create_named_table("Time");
    timeTable["GetFPS"] = &Time::GetFPS;
    timeTable["GetDeltaTime"] = &Time::GetDeltaTime;
    timeTable["GetFixedDeltaTime"] = &Time::GetFixedDeltaTime;
    timeTable["SetFixedDeltaTime"] = &Time::SetFixedDeltaTime;
    timeTable["GetTimeScale"] = &Time::GetTimeScale;
    timeTable["SetTimeScale"] = &Time::SetTimeScale;
    timeTable["GetMaxFPS"] = &Time::GetMaxFPS;
    timeTable["SetMaxFPS"] = &Time::SetMaxFPS;

    sol::table timeMeta = lua.create_table();
    timeMeta[sol::meta_function::index] = [](sol::table t, const std::string& key) -> sol::object {
        if (key == "fps") return sol::make_object(t.lua_state(), Time::GetFPS());
        if (key == "deltaTime") return sol::make_object(t.lua_state(), Time::GetDeltaTime());
        if (key == "timeScale") return sol::make_object(t.lua_state(), Time::GetTimeScale());
        if (key == "time") return sol::make_object(t.lua_state(), static_cast<float>(Time::GetCurrentTime()));
        return sol::nil;
    };
    timeTable[sol::metatable_key] = timeMeta;

    auto engineTable = lua.create_named_table("Engine");
    engineTable["Quit"] = []() {
        if (Engine::Get()) {
            Engine::Get()->Quit();
        }
    };
    engineTable["Exit"] = engineTable["Quit"];

    auto appTable = lua.create_named_table("Application");
    appTable["Quit"] = engineTable["Quit"];
    appTable["Exit"] = engineTable["Quit"];
    appTable["SetMaxFPS"] = [](int fps) { Time::SetMaxFPS(fps); };
    appTable["GetMaxFPS"] = []() -> int { return Time::GetMaxFPS(); };

    engineTable["SetMaxFPS"] = appTable["SetMaxFPS"];
    engineTable["GetMaxFPS"] = appTable["GetMaxFPS"];


    RegisterCoreSystemBindings(lua);
}
