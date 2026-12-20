#pragma once

#include <cassert>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "Scene.h"
#include "SceneAsyncLoader.h"
#include "SceneSerializer.h"
#include "Asset/AssetUUID.h"

namespace rv {

class SceneManager
{
public:
    using AsyncLoadStatus = rv::AsyncLoadStatus;

    SceneManager() = default;
    ~SceneManager();

    void Init();

    std::unique_ptr<Scene> CreateScene(const std::string& sceneName)
    {
        return std::make_unique<Scene>(sceneName);
    }

    Scene& GetActiveScene()
    {
        assert(m_CurrentScene);
        return *m_CurrentScene;
    }

    void SetActiveScene(std::unique_ptr<Scene>&& newScene)
    {
        m_CurrentScene = std::move(newScene);
    }

    std::unique_ptr<Scene> SwapActiveScene(std::unique_ptr<Scene> newScene)
    {
        std::unique_ptr<Scene> oldScene = std::move(m_CurrentScene);
        m_CurrentScene = std::move(newScene);
        return oldScene;
    }

    void PlayScene();
    void PauseScene();
    void StepScene();
    void StopScene();

    bool HasSceneSnapshot() const { return m_HasSnapshot; }
    const json& GetSceneSnapshot() const { return m_SceneSnapshot; }
    void UpdateSceneSnapshot(json snapshot, const std::string& path, bool isDirty = false)
    {
        m_SceneSnapshot = std::move(snapshot);
        m_SnapshotScenePath = path;
        m_SnapshotIsDirty = isDirty;
        m_HasSnapshot = true;
    }

    void SaveScene(const std::string& path);
    void SaveScene(Scene& scene, const std::string& path);
    bool LoadScene(const std::string& path);
    bool LoadScene(const AssetUUID& sceneAsset);

    uint32_t LoadSceneAsync(const std::string& path, bool autoActivate = false);
    uint32_t LoadSceneAsync(const AssetUUID& sceneAsset, bool autoActivate = false);

    uint32_t ChangeSceneAsync(const std::string& path);
    uint32_t ChangeSceneAsync(const AssetUUID& sceneAsset);

    bool IsSceneLoaded(uint32_t taskId) const;
    bool IsSceneLoaded(const std::string& path) const;
    bool IsSceneLoaded(const AssetUUID& sceneAsset) const;

    float GetLoadProgress(uint32_t taskId) const;
    float GetLoadProgress(const std::string& path) const;
    float GetLoadProgress(const AssetUUID& sceneAsset) const;

    AsyncLoadStatus GetLoadStatus(uint32_t taskId) const;
    AsyncLoadStatus GetLoadStatus(const std::string& path) const;
    AsyncLoadStatus GetLoadStatus(const AssetUUID& sceneAsset) const;

    bool ChangeToLoadedScene(uint32_t taskId);
    bool ChangeToLoadedScene(const std::string& path);
    bool ChangeToLoadedScene(const AssetUUID& sceneAsset);

    bool UnloadLoadedScene(uint32_t taskId);
    bool UnloadLoadedScene(const std::string& path);
    bool UnloadLoadedScene(const AssetUUID& sceneAsset);

    bool CancelAsyncLoad(uint32_t taskId);
    bool CancelAsyncLoad(const std::string& path);
    bool CancelAsyncLoad(const AssetUUID& sceneAsset);

    std::vector<std::string> GetLoadedScenePaths() const;
    void ClearAsyncLoads();

    bool ResolveScenePath(const std::string& input, std::filesystem::path& resolved) const;
    bool ResolveScenePath(const AssetUUID& sceneAsset, std::filesystem::path& resolved) const;

    void Update();
    void FixedUpdate();
    void LateUpdate();

    void CaptureAutoloadStates(Scene& scene);
    void RestoreAutoloadStates(Scene& scene);

private:
    uint32_t ResolveTaskId(const std::string& path) const;
    uint32_t ResolveTaskId(const AssetUUID& sceneAsset) const;
    void ActivateSceneInternal(std::unique_ptr<Scene> scenePtr);
    void ActivateLoadedSceneInternal(uint32_t taskId);

private:
    std::unique_ptr<Scene> m_CurrentScene = nullptr;
    SceneSerializer m_SceneSerializer;
    SceneAsyncLoader m_AsyncLoader;

    std::string m_PendingScenePath;
    bool m_HasPendingScene = false;

    bool m_HasPendingLoadedScene = false;
    uint32_t m_PendingLoadedTaskId = 0;

    bool m_HasSnapshot = false;
    json m_SceneSnapshot;
    std::string m_SnapshotScenePath;
    std::string m_SnapshotSceneName;
    bool m_SnapshotIsDirty = false;

    std::unordered_map<std::string, json> m_AutoloadStates;
};

}
