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

    json Serialize() const
    {
        json j;
        j["enabled"] = enabled;
        j["weight"] = weight;
        j["stiffnessScale"] = stiffnessScale;
        j["gravityScale"] = gravityScale;
        j["maxSimulationDistance"] = maxSimulationDistance;
        j["externalForce"] = { externalForce.x, externalForce.y, externalForce.z };
        return j;
    }

    void Deserialize(const json& j)
    {
        enabled = j.value("enabled", true);
        weight = j.value("weight", 1.0f);
        stiffnessScale = j.value("stiffnessScale", 1.0f);
        gravityScale = j.value("gravityScale", 1.0f);
        maxSimulationDistance = j.value("maxSimulationDistance", 0.0f);
        if (j.contains("externalForce") && j["externalForce"].is_array() && j["externalForce"].size() == 3)
        {
            externalForce.x = j["externalForce"][0].get<float>();
            externalForce.y = j["externalForce"][1].get<float>();
            externalForce.z = j["externalForce"][2].get<float>();
        }
    }
};

}
