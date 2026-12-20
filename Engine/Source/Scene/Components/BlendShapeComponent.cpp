#include "rvelapch.h"
#include "Scene/Components/BlendShapeComponent.h"
#include "Scene/Components/SkeletalMeshComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace rv {

void BlendShapeComponent::SetWeight(const std::string& name, float weight)
{
    const float clamped = std::clamp(weight, 0.0f, 1.0f);
    for (auto& entry : shapes)
    {
        if (entry.name == name)
        {
            if (std::abs(entry.weight - clamped) > 1e-6f)
            {
                entry.weight = clamped;
                ++version;
            }
            return;
        }
    }

    shapes.push_back({ name, clamped });
    ++version;
}

float BlendShapeComponent::GetWeight(const std::string& name) const
{
    for (const auto& entry : shapes)
    {
        if (entry.name == name)
            return entry.weight;
    }
    return 0.0f;
}

bool BlendShapeComponent::HasShape(const std::string& name) const
{
    for (const auto& entry : shapes)
    {
        if (entry.name == name)
            return true;
    }
    return false;
}

void BlendShapeComponent::EnsureShape(const std::string& name)
{
    if (!HasShape(name))
    {
        shapes.push_back({ name, 0.0f });
        ++version;
    }
}

void BlendShapeComponent::ResetAllWeights()
{
    bool changed = false;
    for (auto& entry : shapes)
    {
        if (entry.weight != 0.0f)
        {
            entry.weight = 0.0f;
            changed = true;
        }
    }
    if (changed)
        ++version;
}

void BlendShapeComponent::SyncFromHierarchy(entt::registry& reg, entt::entity rootEntity)
{
    std::function<void(entt::entity)> visit = [&](entt::entity e)
    {
        if (!reg.valid(e))
            return;

        if (auto* meshComp = reg.try_get<SkeletalMeshComponent>(e))
        {
            if (auto mesh = meshComp->GetMesh())
            {
                for (const auto& shape : mesh->GetBlendShapes())
                    EnsureShape(shape.name);
            }
        }

        if (const auto* tree = reg.try_get<SceneTreeComponent>(e))
        {
            for (entt::entity child : tree->children)
                visit(child);
        }
    };

    visit(rootEntity);
}

std::vector<std::string> BlendShapeComponent::GetNames() const
{
    std::vector<std::string> names;
    names.reserve(shapes.size());
    for (const auto& entry : shapes)
        names.push_back(entry.name);
    return names;
}

bool BlendShapeComponent::HasAnyNonZeroWeight() const
{
    for (const auto& entry : shapes)
    {
        if (entry.weight > 1e-6f)
            return true;
    }
    return false;
}

json BlendShapeComponent::Serialize() const
{
    json j;
    json arr = json::array();
    for (const auto& entry : shapes)
    {
        arr.push_back({
            { "name", entry.name },
            { "weight", entry.weight }
        });
    }
    j["shapes"] = std::move(arr);
    return j;
}

void BlendShapeComponent::Deserialize(const json& j)
{
    shapes.clear();
    if (j.contains("shapes") && j["shapes"].is_array())
    {
        shapes.reserve(j["shapes"].size());
        for (const auto& item : j["shapes"])
        {
            if (!item.is_object() || !item.contains("name"))
                continue;
            BlendShapeEntry entry;
            entry.name = item["name"].get<std::string>();
            entry.weight = item.contains("weight") ? std::clamp(item["weight"].get<float>(), 0.0f, 1.0f) : 0.0f;
            shapes.push_back(std::move(entry));
        }
    }
    ++version;
}

}
