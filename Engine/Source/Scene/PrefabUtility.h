#pragma once

#include <string>
#include <entt/entt.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>
#include "Asset/AssetUUID.h"

namespace rv {

class Scene;
class Entity;

class PrefabUtility
{
public:
    static Entity Instantiate(
        Scene& scene,
        const AssetUUID& prefabUUID,
        const glm::vec3& position = glm::vec3(0.0f),
        const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        entt::entity parent = entt::null,
        const nlohmann::json& overrides = nlohmann::json::array());

    static Entity CloneEntity(Scene& scene, entt::entity sourceHandle);
    static std::string GenerateUniqueName(Scene& scene, const std::string& originalName);

    static nlohmann::json ComputeOverrides(Scene& scene, entt::entity rootEntity);
    static bool ApplyOverrides(Scene& scene, entt::entity rootEntity, const nlohmann::json& overrides);
};

}
