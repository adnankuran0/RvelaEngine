#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <nlohmann/json.hpp>

namespace rv {

class Scene;
class SceneSerializer;

enum class AsyncLoadStatus
{
    None = 0,
    Loading,
    Loaded,
    Failed,
    Cancelled
};

class SceneAsyncLoader
{
public:
    SceneAsyncLoader() = default;
    ~SceneAsyncLoader();

    SceneAsyncLoader(const SceneAsyncLoader&) = delete;
    SceneAsyncLoader& operator=(const SceneAsyncLoader&) = delete;

    uint32_t StartLoad(const std::string& resolvedPath, const std::string& sceneName, bool autoActivate, bool& outReadyNow);

    bool IsLoaded(uint32_t taskId) const;
    float GetProgress(uint32_t taskId) const;
    AsyncLoadStatus GetStatus(uint32_t taskId) const;
    uint32_t FindTaskIdByPath(const std::string& resolvedPath) const;

    bool EnsureDeserialized(uint32_t taskId, SceneSerializer& serializer);
    std::unique_ptr<Scene> TakeLoadedScene(uint32_t taskId);
    uint32_t Process(SceneSerializer& serializer);

    bool Cancel(uint32_t taskId);
    std::vector<std::string> GetLoadedPaths() const;
    void ClearAll();

private:
    struct AsyncSceneLoadTask
    {
        uint32_t id = 0;
        std::string path;
        std::string sceneName;
        std::atomic<AsyncLoadStatus> status{ AsyncLoadStatus::None };
        std::atomic<float> progress{ 0.0f };
        std::string errorMessage;
        bool autoActivate = false;
        std::atomic<bool> cancelled{ false };

        std::thread workerThread;
        std::atomic<bool> jsonParsed{ false };
        nlohmann::json parsedJson;

        std::unique_ptr<Scene> scene = nullptr;
    };

    std::shared_ptr<AsyncSceneLoadTask> FindTask(uint32_t taskId) const;
    bool DeserializeTaskOnMainThread(AsyncSceneLoadTask& task, SceneSerializer& serializer);

    uint32_t m_NextTaskId = 0;
    mutable std::mutex m_Mutex;
    std::vector<std::shared_ptr<AsyncSceneLoadTask>> m_Tasks;
};

}
