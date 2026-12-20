#pragma once

#include <entt/entt.h>
#include <glm/glm.hpp>
#include <optional>
#include <string>

namespace rv {

class Engine;
class Scene;

enum class AssetDropKind
{
    Unknown = 0,
    Material,
    Script,
    Terrain,
    Prefab
};

struct EntityCreationOptions
{
    entt::entity parent = entt::null;
    glm::vec3 spawnPosition{ 0.0f };
    std::optional<glm::vec3> surfaceNormal;
    bool useSpawnPosition = false;
};

class EditorActions
{
public:
    static entt::entity DrawCreateEntityMenu(Scene& scene, const EntityCreationOptions& options = {});

    static AssetDropKind ClassifyAssetPath(const std::string& pathStr, std::string* outResolvedPrefabPath = nullptr);
    static bool AssignMaterialToEntity(Scene& scene, entt::entity targetEntity, const std::string& assetPath);
    static bool AttachScriptToEntity(Scene& scene, entt::entity targetEntity, const std::string& assetPath);
    static entt::entity InstantiateAssetInScene(Scene& scene, const std::string& assetPath, const glm::vec3& position, entt::entity parent = entt::null);

    static void PlayScene(Engine& engine);
    static void PauseScene(Engine& engine);
    static void StepScene(Engine& engine);
    static void StopScene(Engine& engine);
    static void TogglePlayScene(Engine& engine);

    static void DuplicateSelectedEntities(Scene& scene);
    static void DeleteSelectedEntities(Scene& scene);

    static void NewScene(Engine& engine);
    static void OpenScene(Engine& engine);
    static bool SaveScene(Engine& engine);
    static bool SaveSceneAs(Engine& engine);
    static bool SavePlayModeChanges(Engine& engine);
};

}
