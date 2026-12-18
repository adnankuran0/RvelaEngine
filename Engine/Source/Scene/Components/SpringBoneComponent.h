#pragma once
#include <nlohmann/json.hpp>
#include <glm/glm.hpp>

namespace rv {

using json = nlohmann::json;

struct SpringBoneComponent
{
    bool enabled = true;
    float weight = 1.0f;
    float stiffnessScale = 1.0f;
    float gravityScale = 1.0f;
    float maxSimulationDistance = 0.0f;
    glm::vec3 externalForce{ 0.0f };

    json Serialize() const;
    void Deserialize(const json& j);
};

}
