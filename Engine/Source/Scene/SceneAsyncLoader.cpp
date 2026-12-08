#include "rvelapch.h"
#include "SceneAsyncLoader.h"
#include "Scene.h"
#include "SceneSerializer.h"
#include "Core/VFS.h"
#include "Core/Log.h"

namespace rv {

SceneAsyncLoader::~SceneAsyncLoader()
{
    ClearAll();
}

std::shared_ptr<SceneAsyncLoader::AsyncSceneLoadTask> SceneAsyncLoader::FindTask(uint32_t taskId) const
{
    if (taskId == 0)
        return nullptr;

    std::lock_guard<std::mutex> lock(m_Mutex);
    for (const auto& task : m_Tasks)
    {
        if (task->id == taskId)
            return task;
    }
    return nullptr;
}

uint32_t SceneAsyncLoader::FindTaskIdByPath(const std::string& resolvedPath) const
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    for (const auto& task : m_Tasks)
    {
        if (task->path == resolvedPath)
            return task->id;
    }
    return 0;
}

uint32_t SceneAsyncLoader::StartLoad(const std::string& resolvedPath, const std::string& sceneName, bool autoActivate, bool& outReadyNow)
{
    outReadyNow = false;

    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto& task : m_Tasks)
        {
            if (task->path == resolvedPath && !task->cancelled.load())
            {
                if (autoActivate)
                    task->autoActivate = true;

                if (task->status.load() == AsyncLoadStatus::Loaded && autoActivate)
                    outReadyNow = true;

                return task->id;
            }
        }
    }

    auto task = std::make_shared<AsyncSceneLoadTask>();
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        task->id = ++m_NextTaskId;
        task->path = resolvedPath;
        task->sceneName = sceneName;
        task->autoActivate = autoActivate;
        task->status.store(AsyncLoadStatus::Loading);
        task->progress.store(0.05f);
        m_Tasks.push_back(task);
    }

    task->workerThread = std::thread([task]()
    {
        task->progress.store(0.1f);

        std::string sceneText;
        if (VFS::Get().IsMounted())
        {
            if (!VFS::Get().ReadTextFile(task->path, sceneText))
            {
                if (task->path.rfind("Assets/", 0) != 0)
                    VFS::Get().ReadTextFile("Assets/" + task->path, sceneText);
            }
        }

        if (sceneText.empty())
        {
            std::ifstream stream(task->path);
            if (stream.is_open())
            {
                std::stringstream buffer;
                buffer << stream.rdbuf();
                sceneText = buffer.str();
            }
        }

        if (sceneText.empty())
        {
            task->errorMessage = "Scene file could not be opened: " + task->path;
            task->progress.store(0.0f);
            task->status.store(AsyncLoadStatus::Failed);
            LOG_ERROR("{}", task->errorMessage);
            return;
        }

        if (task->cancelled.load())
        {
            task->status.store(AsyncLoadStatus::Cancelled);
            return;
        }

        task->progress.store(0.3f);
        try
        {
            task->parsedJson = nlohmann::json::parse(sceneText);
        }
        catch (const std::exception& e)
        {
            task->errorMessage = std::string("JSON parse error in ") + task->path + ": " + e.what();
            task->progress.store(0.0f);
            task->status.store(AsyncLoadStatus::Failed);
            LOG_ERROR("{}", task->errorMessage);
            return;
        }

        if (task->cancelled.load())
        {
            task->status.store(AsyncLoadStatus::Cancelled);
            return;
        }

        if (!task->parsedJson.is_object() || !task->parsedJson.contains("Entities") || !task->parsedJson["Entities"].is_array())
        {
            task->errorMessage = "Invalid scene data (expected an Entities array): " + task->path;
            task->progress.store(0.0f);
            task->status.store(AsyncLoadStatus::Failed);
            LOG_ERROR("{}", task->errorMessage);
            return;
        }

        task->progress.store(0.85f);
        task->jsonParsed.store(true);
    });

    return task->id;
}

bool SceneAsyncLoader::IsLoaded(uint32_t taskId) const
{
    auto task = FindTask(taskId);
    return task && task->status.load() == AsyncLoadStatus::Loaded;
}

float SceneAsyncLoader::GetProgress(uint32_t taskId) const
{
    auto task = FindTask(taskId);
    return task ? task->progress.load() : 0.0f;
}

AsyncLoadStatus SceneAsyncLoader::GetStatus(uint32_t taskId) const
{
    auto task = FindTask(taskId);
    return task ? task->status.load() : AsyncLoadStatus::None;
}

bool SceneAsyncLoader::DeserializeTaskOnMainThread(AsyncSceneLoadTask& task, SceneSerializer& serializer)
{
    task.progress.store(0.9f);
    auto scenePtr = std::make_unique<Scene>(task.sceneName);
    try
    {
        serializer.DeserializeScene(*scenePtr, task.parsedJson);
        scenePtr->SetPath(task.path);
        task.scene = std::move(scenePtr);
        task.parsedJson.clear();
        task.progress.store(1.0f);
        task.status.store(AsyncLoadStatus::Loaded);
        return true;
    }
    catch (const std::exception& e)
    {
        task.errorMessage = std::string("Scene deserialization failed: ") + e.what();
        task.status.store(AsyncLoadStatus::Failed);
        LOG_ERROR("{}", task.errorMessage);
        return false;
    }
}

bool SceneAsyncLoader::EnsureDeserialized(uint32_t taskId, SceneSerializer& serializer)
{
    auto task = FindTask(taskId);
    if (!task)
        return false;

    if (task->status.load() == AsyncLoadStatus::Loaded)
        return true;

    if (task->jsonParsed.load() && task->scene == nullptr)
        return DeserializeTaskOnMainThread(*task, serializer);

    LOG_WARN("Cannot change to scene '{}': still loading (status: {})", task->path, static_cast<int>(task->status.load()));
    return false;
}

std::unique_ptr<Scene> SceneAsyncLoader::TakeLoadedScene(uint32_t taskId)
{
    std::unique_ptr<Scene> result = nullptr;
    std::shared_ptr<AsyncSceneLoadTask> removedTask = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto it = m_Tasks.begin(); it != m_Tasks.end(); ++it)
        {
            if ((*it)->id == taskId)
            {
                removedTask = *it;
                result = std::move((*it)->scene);
                m_Tasks.erase(it);
                break;
            }
        }
    }

    if (removedTask && removedTask->workerThread.joinable())
        removedTask->workerThread.join();

    return result;
}

uint32_t SceneAsyncLoader::Process(SceneSerializer& serializer)
{
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto& task : m_Tasks)
        {
            if (task->workerThread.joinable() &&
                (task->jsonParsed.load() ||
                 task->status.load() == AsyncLoadStatus::Failed ||
                 task->status.load() == AsyncLoadStatus::Cancelled))
            {
                task->workerThread.join();
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto& task : m_Tasks)
        {
            if (task->cancelled.load())
                continue;

            if (task->status.load() == AsyncLoadStatus::Loading && task->jsonParsed.load() && task->scene == nullptr)
            {
                DeserializeTaskOnMainThread(*task, serializer);
                break;
            }
        }
    }

    std::lock_guard<std::mutex> lock(m_Mutex);
    for (const auto& task : m_Tasks)
    {
        if (task->autoActivate && task->status.load() == AsyncLoadStatus::Loaded && task->scene != nullptr)
            return task->id;
    }
    return 0;
}

bool SceneAsyncLoader::Cancel(uint32_t taskId)
{
    std::shared_ptr<AsyncSceneLoadTask> taskToCancel = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto it = m_Tasks.begin(); it != m_Tasks.end(); ++it)
        {
            if ((*it)->id == taskId)
            {
                taskToCancel = *it;
                taskToCancel->cancelled.store(true);
                m_Tasks.erase(it);
                break;
            }
        }
    }

    if (taskToCancel)
    {
        if (taskToCancel->workerThread.joinable())
            taskToCancel->workerThread.join();
        return true;
    }
    return false;
}

std::vector<std::string> SceneAsyncLoader::GetLoadedPaths() const
{
    std::vector<std::string> result;
    std::lock_guard<std::mutex> lock(m_Mutex);
    for (const auto& task : m_Tasks)
    {
        if (task->status.load() == AsyncLoadStatus::Loaded)
            result.push_back(task->path);
    }
    return result;
}

void SceneAsyncLoader::ClearAll()
{
    std::vector<std::shared_ptr<AsyncSceneLoadTask>> tasksToJoin;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto& task : m_Tasks)
            task->cancelled.store(true);

        tasksToJoin = std::move(m_Tasks);
        m_Tasks.clear();
    }

    for (auto& task : tasksToJoin)
    {
        if (task->workerThread.joinable())
            task->workerThread.join();
    }
}

}
