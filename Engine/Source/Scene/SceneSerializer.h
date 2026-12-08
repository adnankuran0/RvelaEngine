#pragma once

#include <string>
#include <unordered_set>
#include <entt/entt.h>
#include "Scene.h"

namespace rv {

class SceneSerializer
{
public:
    void SaveScene(Scene& scene, const std::string& path);
    bool LoadScene(Scene& scene, const std::string& path);

    static json SerializeScene(Scene& scene);
    static void DeserializeScene(Scene& scene, const json& j);

    static json SerializeEntity(Scene& scene, entt::entity e, bool serializePrefabAsInstance = true);
    static void DeserializeEntityComponents(Scene& scene, entt::entity handle, const json& entityJson);

private:
    static void SerializeHierarchyRecursively(
        Scene& scene,
        entt::entity current,
        json& outEntitiesArray,
        const std::unordered_set<entt::entity>& prefabChildren);
    static void CollectChildrenRecursively(
        Scene& scene,
        entt::entity e,
        std::unordered_set<entt::entity>& out);
};

}
