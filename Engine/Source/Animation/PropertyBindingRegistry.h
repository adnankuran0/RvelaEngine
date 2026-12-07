#pragma once
#include <entt/entt.h>
#include <functional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace rv::Animation {

class PropertyBindingRegistry
{
public:
    template<typename T>
    struct Binding
    {
        std::function<bool(entt::registry&, entt::entity)> isValid;
        std::function<void(entt::registry&, entt::entity, const T&)> setter;
        std::function<T(entt::registry&, entt::entity)> getter;
    };

    static PropertyBindingRegistry& Get()
    {
        static PropertyBindingRegistry instance;
        return instance;
    }

    template<typename T>
    void Register(
        const std::string& path,
        std::function<bool(entt::registry&, entt::entity)> valid,
        std::function<void(entt::registry&, entt::entity, const T&)> set,
        std::function<T(entt::registry&, entt::entity)> get)
    {
        GetMap<T>()[path] = { std::move(valid), std::move(set), std::move(get) };
    }

    template<typename T>
    T GetCurrentValue(entt::registry& reg, entt::entity e, const std::string& path, const T& fallback = T{}) const
    {
        const auto& bindings = GetMap<T>();
        if (auto it = bindings.find(path); it != bindings.end() && it->second.isValid(reg, e))
            return it->second.getter(reg, e);
        return fallback;
    }

    template<typename T>
    void Apply(entt::registry& reg, entt::entity e, const std::string& path, const T& val) const
    {
        const auto& bindings = GetMap<T>();
        if (auto it = bindings.find(path); it != bindings.end() && it->second.isValid(reg, e))
            it->second.setter(reg, e, val);
    }

    const auto& GetBoolBindings() const { return m_BoolBindings; }
    const auto& GetFloatBindings() const { return m_FloatBindings; }
    const auto& GetVec2Bindings() const { return m_Vec2Bindings; }
    const auto& GetVec3Bindings() const { return m_Vec3Bindings; }
    const auto& GetVec4Bindings() const { return m_Vec4Bindings; }
    const auto& GetQuatBindings() const { return m_QuatBindings; }

private:
    template<typename T>
    std::unordered_map<std::string, Binding<T>>& GetMap()
    {
        if constexpr (std::is_same_v<T, bool>) return m_BoolBindings;
        else if constexpr (std::is_same_v<T, float>) return m_FloatBindings;
        else if constexpr (std::is_same_v<T, glm::vec2>) return m_Vec2Bindings;
        else if constexpr (std::is_same_v<T, glm::vec3>) return m_Vec3Bindings;
        else if constexpr (std::is_same_v<T, glm::vec4>) return m_Vec4Bindings;
        else if constexpr (std::is_same_v<T, glm::quat>) return m_QuatBindings;
        else static_assert(!sizeof(T*), "Unsupported property binding type");
    }

    template<typename T>
    const std::unordered_map<std::string, Binding<T>>& GetMap() const
    {
        if constexpr (std::is_same_v<T, bool>) return m_BoolBindings;
        else if constexpr (std::is_same_v<T, float>) return m_FloatBindings;
        else if constexpr (std::is_same_v<T, glm::vec2>) return m_Vec2Bindings;
        else if constexpr (std::is_same_v<T, glm::vec3>) return m_Vec3Bindings;
        else if constexpr (std::is_same_v<T, glm::vec4>) return m_Vec4Bindings;
        else if constexpr (std::is_same_v<T, glm::quat>) return m_QuatBindings;
        else static_assert(!sizeof(T*), "Unsupported property binding type");
    }

    std::unordered_map<std::string, Binding<bool>> m_BoolBindings;
    std::unordered_map<std::string, Binding<float>> m_FloatBindings;
    std::unordered_map<std::string, Binding<glm::vec2>> m_Vec2Bindings;
    std::unordered_map<std::string, Binding<glm::vec3>> m_Vec3Bindings;
    std::unordered_map<std::string, Binding<glm::vec4>> m_Vec4Bindings;
    std::unordered_map<std::string, Binding<glm::quat>> m_QuatBindings;
};

}
