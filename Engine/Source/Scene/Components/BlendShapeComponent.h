#pragma once
#include <entt/entt.h>
#include <nlohmann/json.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace rv {

using json = nlohmann::json;

class Scene;

struct BlendShapeEntry
{
    std::string name;
    float weight = 0.0f;
};

struct BlendShapeComponent
{
    std::vector<BlendShapeEntry> shapes;
    uint64_t version = 1;

    void SetWeight(const std::string& name, float weight);
    float GetWeight(const std::string& name) const;
    bool HasShape(const std::string& name) const;
    void EnsureShape(const std::string& name);
    void ResetAllWeights();
    void SyncFromHierarchy(entt::registry& reg, entt::entity rootEntity);
    std::vector<std::string> GetNames() const;
    bool HasAnyNonZeroWeight() const;

    json Serialize() const;
    void Deserialize(const json& j);
};

}
