#include "rvelapch.h"
#include "SceneTreeComponent.h"

using namespace rv;

std::string SceneTreeComponent::Serialize() const
{
    json j;
    j["parentUUID"] = parentUUID;
    j["isSelfActive"] = isSelfActive;
    return j.dump(4);
}

void SceneTreeComponent::Deserialize(const json& j)
{
    parentUUID = j.at("parentUUID").get<EntityUUID>();
    isSelfActive = j.value("isSelfActive", true);
}
