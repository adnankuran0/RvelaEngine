#pragma once
#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include <glm/glm.hpp>
#include <cmath>
#include <functional>
#include <type_traits>
#include <vector>

namespace rv::UI {

template<typename T>
struct MultiValue
{
    T value{};
    bool isMixed = false;
    bool valid = false;
};

template<typename T>
inline bool ValuesEqual(const T& a, const T& b)
{
    if constexpr (std::is_same_v<T, float>)
    {
        return std::abs(a - b) <= 1e-5f;
    }
    else if constexpr (std::is_same_v<T, glm::vec2>)
    {
        return std::abs(a.x - b.x) <= 1e-5f && std::abs(a.y - b.y) <= 1e-5f;
    }
    else if constexpr (std::is_same_v<T, glm::vec3>)
    {
        return std::abs(a.x - b.x) <= 1e-5f && std::abs(a.y - b.y) <= 1e-5f && std::abs(a.z - b.z) <= 1e-5f;
    }
    else if constexpr (std::is_same_v<T, glm::vec4>)
    {
        return std::abs(a.x - b.x) <= 1e-5f && std::abs(a.y - b.y) <= 1e-5f && std::abs(a.z - b.z) <= 1e-5f && std::abs(a.w - b.w) <= 1e-5f;
    }
    else
    {
        return a == b;
    }
}

template<typename Target, typename Getter>
auto EvaluateMultiValue(const std::vector<Target>& targets, Getter&& getter)
{
    using Val = std::decay_t<decltype(getter(targets[0]))>;
    MultiValue<Val> result;
    if (targets.empty())
        return result;

    result.valid = true;
    result.value = getter(targets[0]);
    for (size_t i = 1; i < targets.size(); ++i)
    {
        if (!ValuesEqual(result.value, getter(targets[i])))
        {
            result.isMixed = true;
            break;
        }
    }
    return result;
}

template<typename Target, typename Setter>
void ApplyToAll(std::vector<Target>& targets, Setter&& setter)
{
    for (auto& target : targets)
        setter(target);
}

inline bool MixedCheckbox(const char* id, bool& val, bool isMixed)
{
    bool temp = isMixed ? false : val;
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::Checkbox(id, &temp);
    if (isMixed)
        ImGui::PopItemFlag();
    if (changed)
        val = temp;
    return changed;
}

inline bool MixedSliderFloat(const char* id, float& val, float minV, float maxV, bool isMixed, const char* fmt = "%.2f")
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::SliderFloat(id, &val, minV, maxV, isMixed ? "-" : fmt);
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedDragFloat(const char* id, float& val, float speed, float minV, float maxV, bool isMixed, const char* fmt = "%.2f")
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::DragFloat(id, &val, speed, minV, maxV, isMixed ? "-" : fmt);
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedDragInt(const char* id, int& val, float speed, int minV, int maxV, bool isMixed)
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::DragInt(id, &val, speed, minV, maxV, isMixed ? "-" : "%d");
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedDragFloat2(const char* id, float* v, float speed, bool isMixed, const char* fmt = "%.2f")
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::DragFloat2(id, v, speed, 0.0f, 0.0f, isMixed ? "-" : fmt);
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedDragFloat3(const char* id, float* v, float speed, bool isMixed, const char* fmt = "%.2f")
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::DragFloat3(id, v, speed, 0.0f, 0.0f, isMixed ? "-" : fmt);
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedDragFloat4(const char* id, float* v, float speed, bool isMixed, const char* fmt = "%.2f")
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::DragFloat4(id, v, speed, 0.0f, 0.0f, isMixed ? "-" : fmt);
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedColorEdit3(const char* id, float* col, bool isMixed)
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::ColorEdit3(id, col);
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedColorEdit4(const char* id, float* col, bool isMixed)
{
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = ImGui::ColorEdit4(id, col);
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

inline bool MixedCombo(const char* id, int& currentItem, const char* const items[], int itemsCount, bool isMixed)
{
    const char* preview = (isMixed || currentItem < 0 || currentItem >= itemsCount) ? "-" : items[currentItem];
    if (isMixed)
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool changed = false;
    if (ImGui::BeginCombo(id, preview))
    {
        for (int i = 0; i < itemsCount; ++i)
        {
            const bool isSelected = (!isMixed && currentItem == i);
            if (ImGui::Selectable(items[i], isSelected))
            {
                currentItem = i;
                changed = true;
            }
            if (isSelected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (isMixed)
        ImGui::PopItemFlag();
    return changed;
}

}
