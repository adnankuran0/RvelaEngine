#include "rvelapch.h"
#include "Asset/AssetRegistry.h"
#include "Scene/Environment.h"
#include "Core/Path.h"
#include "SceneManager.h"
#include "Entity.h"
#include "Systems/TransformSystem.h"
#include "Components/AutoloadComponent.h"
#include "Components/ScriptComponent.h"
#include "Components/TransformComponent.h"
#include "Script/ScriptSystem.h"
#include "Script/ScriptUtils.h"
#include "Asset/AssetManager.h"
#include "Core/VFS.h"
#include "Core/Log.h"

namespace rv {

namespace
{
    bool ResolveSceneFile(const std::string& input, std::filesystem::path& resolved)
    {
        if (input.empty())
        {
            LOG_ERROR("Cannot change scene: path is empty");
            return false;
        }

        std::string normalizedInput = input;
        std::replace(normalizedInput.begin(), normalizedInput.end(), '\\', '/');

        std::filesystem::path requested(normalizedInput);
        if (requested.extension().empty())
        {
            requested += ".rscene";
            normalizedInput += ".rscene";
        }
        else if (requested.extension() != ".rscene")
        {
            LOG_ERROR("Cannot change scene: expected a .rscene file, got '{}'", input);
            return false;
        }

        std::vector<std::filesystem::path> candidates;
        if (requested.is_absolute())
        {
            candidates.push_back(requested);
        }
        else
        {
            const auto& assetDir = AssetManager::Get().GetRegistry().GetAssetDir();
            if (!assetDir.empty())
            {
                candidates.push_back(assetDir / requested);
                candidates.push_back(assetDir.parent_path() / requested);
            }
            candidates.push_back(requested);
        }

        if (VFS::Get().IsMounted())
        {
            std::vector<std::string> vfsCandidates = {
                normalizedInput,
                "Assets/" + normalizedInput,
                "Assets/Scenes/" + requested.filename().generic_string()
            };
            for (const auto& candidate : candidates)
                vfsCandidates.push_back(candidate.generic_string());

            for (const auto& vfsPath : vfsCandidates)
            {
                if (VFS::Get().FileExists(vfsPath))
                {
                    resolved = vfsPath;
                    return true;
                }
            }
        }

        for (const auto& candidate : candidates)
        {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(candidate, ec) || ec)
                continue;

            resolved = std::filesystem::absolute(candidate, ec);
            if (ec)
                resolved = candidate;
            resolved = resolved.lexically_normal();
            return true;
        }

        LOG_ERROR("Cannot change scene: file does not exist: {}", input);
        return false;
    }

    void MarkAutoloadDescendantsReady(Scene& scene, entt::entity parent)
    {
        if (!scene.HasComponent<SceneTreeComponent>(parent))
            return;

        const auto& children = scene.GetComponent<SceneTreeComponent>(parent).children;
        for (entt::entity child : children)
        {
            if (scene.HasComponent<ScriptComponent>(child))
            {
                auto& sc = scene.GetComponent<ScriptComponent>(child);
                if (!scene.GetScriptSystem().GetScriptInstance(child).valid())
                    scene.GetScriptSystem().BindLuaScript(sc, child);
                scene.GetScriptSystem().MarkRuntimeInitialized(child);
            }
            MarkAutoloadDescendantsReady(scene, child);
        }
    }
}

SceneManager::~SceneManager()
{
    ClearAsyncLoads();
}

void SceneManager::Init()
{
    auto emptyScene = CreateScene("EmptyScene");
    Path defaultHdr = ENGINE_PATH("Textures/skybox/environment.hdr");
    if (defaultHdr.Exists())
        emptyScene->GetEnvironment().GetSkybox().InitHDR(defaultHdr);
    SetActiveScene(std::move(emptyScene));
}

bool SceneManager::ResolveScenePath(const std::string& input, std::filesystem::path& resolved) const
{
    if (input.empty())
    {
        LOG_ERROR("Cannot resolve scene: path is empty");
        return false;
    }

    if (input.length() == 36 && input[8] == '-' && input[13] == '-' && input[18] == '-' && input[23] == '-')
    {
        AssetUUID uuid = AssetUUID::FromString(input);
        if (uuid.IsValid())
            return ResolveScenePath(uuid, resolved);
    }

    auto& registry = AssetManager::Get().GetRegistry();
    AssetUUID uuid = registry.GetUUID(input);
    if (uuid.IsValid())
        return ResolveScenePath(uuid, resolved);

    return ResolveSceneFile(input, resolved);
}

bool SceneManager::ResolveScenePath(const AssetUUID& sceneAsset, std::filesystem::path& resolved) const
{
    if (!sceneAsset.IsValid())
    {
        LOG_ERROR("Cannot change scene: AssetHandle is invalid");
        return false;
    }

    auto& registry = AssetManager::Get().GetRegistry();
    if (!registry.Exists(sceneAsset))
    {
        LOG_ERROR("Cannot change scene: AssetHandle is not registered: {}", sceneAsset.ToString());
        return false;
    }

    const std::filesystem::path path = registry.GetPath(sceneAsset);
    if (path.extension() != ".rscene")
    {
        LOG_ERROR("Cannot change scene: AssetHandle does not refer to a .rscene file: {}", sceneAsset.ToString());
        return false;
    }

    return ResolveSceneFile(path.string(), resolved);
}

uint32_t SceneManager::ResolveTaskId(const std::string& path) const
{
    std::filesystem::path resolved;
    if (!ResolveScenePath(path, resolved))
        return 0;
    return m_AsyncLoader.FindTaskIdByPath(resolved.string());
}

uint32_t SceneManager::ResolveTaskId(const AssetUUID& sceneAsset) const
{
    std::filesystem::path resolved;
    if (!ResolveScenePath(sceneAsset, resolved))
        return 0;
    return m_AsyncLoader.FindTaskIdByPath(resolved.string());
}

void SceneManager::PlayScene()
{
    if (!m_CurrentScene)
        return;

    if (m_CurrentScene->GetState() == SceneState::EDIT)
    {
        m_SceneSnapshot = m_SceneSerializer.SerializeScene(*m_CurrentScene);
        m_SnapshotScenePath = m_CurrentScene->GetPath();
        m_SnapshotSceneName = m_CurrentScene->GetName();
        m_SnapshotIsDirty = m_CurrentScene->IsDirty();
        m_HasSnapshot = true;

        m_CurrentScene->SetState(SceneState::PLAY);
    }
    else if (m_CurrentScene->GetState() == SceneState::PAUSE)
    {
        m_CurrentScene->SetState(SceneState::PLAY);
    }
}

void SceneManager::PauseScene()
{
    if (!m_CurrentScene)
        return;

    if (m_CurrentScene->GetState() == SceneState::PLAY)
        m_CurrentScene->SetState(SceneState::PAUSE);
}

void SceneManager::StepScene()
{
    if (!m_CurrentScene)
        return;

    if (m_CurrentScene->GetState() == SceneState::PAUSE)
        m_CurrentScene->Step();
}

void SceneManager::StopScene()
{
    m_HasPendingScene = false;
    m_PendingScenePath.clear();
    m_HasPendingLoadedScene = false;
    m_PendingLoadedTaskId = 0;
    m_AutoloadStates.clear();
    ClearAsyncLoads();

    if (!m_CurrentScene)
        return;

    if (m_CurrentScene->GetState() == SceneState::PLAY || m_CurrentScene->GetState() == SceneState::PAUSE)
    {
        m_CurrentScene->SetState(SceneState::EDIT);

        if (m_HasSnapshot)
        {
            std::unique_ptr<Scene> restoredScene = CreateScene(m_SnapshotSceneName.empty() ? "Untitled" : m_SnapshotSceneName);
            restoredScene->SetPath(m_SnapshotScenePath);
            m_SceneSerializer.DeserializeScene(*restoredScene, m_SceneSnapshot);
            restoredScene->SetDirty(m_SnapshotIsDirty);
            SetActiveScene(std::move(restoredScene));
            if (m_CurrentScene)
                m_CurrentScene->GetTransformSystem().Update();

            m_HasSnapshot = false;
            m_SceneSnapshot.clear();
        }
    }
}

void SceneManager::SaveScene(const std::string& path)
{
    m_SceneSerializer.SaveScene(GetActiveScene(), path);
}

void SceneManager::SaveScene(Scene& scene, const std::string& path)
{
    m_SceneSerializer.SaveScene(scene, path);
}

bool SceneManager::LoadScene(const std::string& path)
{
    std::filesystem::path resolved;
    if (!ResolveScenePath(path, resolved))
        return false;

    const std::string resolvedStr = resolved.string();
    if (ChangeToLoadedScene(resolvedStr))
        return true;

    m_PendingScenePath = resolvedStr;
    m_HasPendingScene = true;
    return true;
}

bool SceneManager::LoadScene(const AssetUUID& sceneAsset)
{
    std::filesystem::path resolved;
    if (!ResolveScenePath(sceneAsset, resolved))
        return false;

    return LoadScene(resolved.string());
}

uint32_t SceneManager::LoadSceneAsync(const std::string& path, bool autoActivate)
{
    std::filesystem::path resolved;
    if (!ResolveScenePath(path, resolved))
        return 0;

    bool readyNow = false;
    uint32_t taskId = m_AsyncLoader.StartLoad(resolved.string(), resolved.stem().string(), autoActivate, readyNow);
    if (readyNow)
    {
        m_PendingLoadedTaskId = taskId;
        m_HasPendingLoadedScene = true;
    }
    return taskId;
}

uint32_t SceneManager::LoadSceneAsync(const AssetUUID& sceneAsset, bool autoActivate)
{
    std::filesystem::path resolved;
    if (!ResolveScenePath(sceneAsset, resolved))
        return 0;

    return LoadSceneAsync(resolved.string(), autoActivate);
}

uint32_t SceneManager::ChangeSceneAsync(const std::string& path)
{
    return LoadSceneAsync(path, true);
}

uint32_t SceneManager::ChangeSceneAsync(const AssetUUID& sceneAsset)
{
    return LoadSceneAsync(sceneAsset, true);
}

bool SceneManager::IsSceneLoaded(uint32_t taskId) const
{
    return m_AsyncLoader.IsLoaded(taskId);
}

bool SceneManager::IsSceneLoaded(const std::string& path) const
{
    return m_AsyncLoader.IsLoaded(ResolveTaskId(path));
}

bool SceneManager::IsSceneLoaded(const AssetUUID& sceneAsset) const
{
    return m_AsyncLoader.IsLoaded(ResolveTaskId(sceneAsset));
}

float SceneManager::GetLoadProgress(uint32_t taskId) const
{
    return m_AsyncLoader.GetProgress(taskId);
}

float SceneManager::GetLoadProgress(const std::string& path) const
{
    return m_AsyncLoader.GetProgress(ResolveTaskId(path));
}

float SceneManager::GetLoadProgress(const AssetUUID& sceneAsset) const
{
    return m_AsyncLoader.GetProgress(ResolveTaskId(sceneAsset));
}

SceneManager::AsyncLoadStatus SceneManager::GetLoadStatus(uint32_t taskId) const
{
    return m_AsyncLoader.GetStatus(taskId);
}

SceneManager::AsyncLoadStatus SceneManager::GetLoadStatus(const std::string& path) const
{
    return m_AsyncLoader.GetStatus(ResolveTaskId(path));
}

SceneManager::AsyncLoadStatus SceneManager::GetLoadStatus(const AssetUUID& sceneAsset) const
{
    return m_AsyncLoader.GetStatus(ResolveTaskId(sceneAsset));
}

bool SceneManager::ChangeToLoadedScene(uint32_t taskId)
{
    if (!m_AsyncLoader.EnsureDeserialized(taskId, m_SceneSerializer))
        return false;

    m_PendingLoadedTaskId = taskId;
    m_HasPendingLoadedScene = true;
    return true;
}

bool SceneManager::ChangeToLoadedScene(const std::string& path)
{
    uint32_t taskId = ResolveTaskId(path);
    return taskId != 0 && ChangeToLoadedScene(taskId);
}

bool SceneManager::ChangeToLoadedScene(const AssetUUID& sceneAsset)
{
    uint32_t taskId = ResolveTaskId(sceneAsset);
    return taskId != 0 && ChangeToLoadedScene(taskId);
}

bool SceneManager::CancelAsyncLoad(uint32_t taskId)
{
    return m_AsyncLoader.Cancel(taskId);
}

bool SceneManager::CancelAsyncLoad(const std::string& path)
{
    uint32_t taskId = ResolveTaskId(path);
    return taskId != 0 && m_AsyncLoader.Cancel(taskId);
}

bool SceneManager::CancelAsyncLoad(const AssetUUID& sceneAsset)
{
    uint32_t taskId = ResolveTaskId(sceneAsset);
    return taskId != 0 && m_AsyncLoader.Cancel(taskId);
}

bool SceneManager::UnloadLoadedScene(uint32_t taskId)
{
    return CancelAsyncLoad(taskId);
}

bool SceneManager::UnloadLoadedScene(const std::string& path)
{
    return CancelAsyncLoad(path);
}

bool SceneManager::UnloadLoadedScene(const AssetUUID& sceneAsset)
{
    return CancelAsyncLoad(sceneAsset);
}

std::vector<std::string> SceneManager::GetLoadedScenePaths() const
{
    return m_AsyncLoader.GetLoadedPaths();
}

void SceneManager::ClearAsyncLoads()
{
    m_AsyncLoader.ClearAll();
}

void SceneManager::ActivateSceneInternal(std::unique_ptr<Scene> scenePtr)
{
    if (!scenePtr)
        return;

    const SceneState previousState = m_CurrentScene ? m_CurrentScene->GetState() : SceneState::EDIT;
    if (m_CurrentScene && (previousState == SceneState::PLAY || previousState == SceneState::PAUSE))
        CaptureAutoloadStates(*m_CurrentScene);

    if (m_CurrentScene && previousState != SceneState::EDIT)
    {
        m_CurrentScene->SetChangingScene(true);
        m_CurrentScene->SetState(SceneState::EDIT);
    }

    SetActiveScene(std::move(scenePtr));
    if (m_CurrentScene)
        m_CurrentScene->GetTransformSystem().Update();

    AssetManager::Get().UnloadUnusedAssets();

    if (previousState == SceneState::PLAY)
    {
        m_CurrentScene->SetState(SceneState::PLAY);
    }
    else if (previousState == SceneState::PAUSE)
    {
        m_CurrentScene->SetState(SceneState::PLAY);
        m_CurrentScene->SetState(SceneState::PAUSE);
    }
}

void SceneManager::ActivateLoadedSceneInternal(uint32_t taskId)
{
    std::unique_ptr<Scene> sceneToActivate = m_AsyncLoader.TakeLoadedScene(taskId);
    if (sceneToActivate)
        ActivateSceneInternal(std::move(sceneToActivate));
}

void SceneManager::Update()
{
    if (m_CurrentScene)
        m_CurrentScene->Update();

    uint32_t autoActivateTaskId = m_AsyncLoader.Process(m_SceneSerializer);
    if (autoActivateTaskId != 0)
        ActivateLoadedSceneInternal(autoActivateTaskId);

    if (m_HasPendingLoadedScene)
    {
        uint32_t taskId = m_PendingLoadedTaskId;
        m_HasPendingLoadedScene = false;
        m_PendingLoadedTaskId = 0;
        ActivateLoadedSceneInternal(taskId);
    }
    else if (m_HasPendingScene)
    {
        const std::string pendingPath = std::move(m_PendingScenePath);
        m_HasPendingScene = false;
        m_PendingScenePath.clear();

        const std::filesystem::path path(pendingPath);
        std::unique_ptr<Scene> scenePtr = CreateScene(path.stem().string());
        if (!m_SceneSerializer.LoadScene(*scenePtr, pendingPath))
            return;

        ActivateSceneInternal(std::move(scenePtr));
    }
}

void SceneManager::CaptureAutoloadStates(Scene& scene)
{
    m_AutoloadStates.clear();
    auto view = scene.GetRegistry().view<AutoloadComponent>();
    for (auto e : view)
    {
        const auto& ac = view.get<AutoloadComponent>(e);
        json state = json::object();
        if (scene.HasComponent<ScriptComponent>(e))
        {
            sol::table luaInst = scene.GetScriptSystem().GetScriptInstance(e);
            if (luaInst.valid())
                state["lua"] = ScriptUtils::SerializeLuaInstanceData(luaInst);
        }
        if (scene.HasComponent<TransformComponent>(e))
        {
            const auto& tc = scene.GetComponent<TransformComponent>(e);
            const auto& pos = tc.GetPosition();
            const auto& rot = tc.GetEulerRotation();
            const auto& scl = tc.GetScale();
            state["transform"] = {
                { "position", { pos.x, pos.y, pos.z } },
                { "rotation", { rot.x, rot.y, rot.z } },
                { "scale", { scl.x, scl.y, scl.z } }
            };
        }
        m_AutoloadStates[ac.name] = state;
    }
}

void SceneManager::RestoreAutoloadStates(Scene& scene)
{
    if (m_AutoloadStates.empty())
        return;

    auto view = scene.GetRegistry().view<AutoloadComponent>();
    for (auto e : view)
    {
        const auto& ac = view.get<AutoloadComponent>(e);
        auto it = m_AutoloadStates.find(ac.name);
        if (it == m_AutoloadStates.end())
            continue;

        const json& state = it->second;
        if (state.contains("transform") && scene.HasComponent<TransformComponent>(e))
        {
            auto& tc = scene.GetComponent<TransformComponent>(e);
            const auto& t = state["transform"];
            if (t.contains("position"))
                tc.SetPosition(glm::vec3(t["position"][0], t["position"][1], t["position"][2]));
            if (t.contains("rotation"))
                tc.SetEulerRotation(glm::vec3(t["rotation"][0], t["rotation"][1], t["rotation"][2]));
            if (t.contains("scale"))
                tc.SetScale(glm::vec3(t["scale"][0], t["scale"][1], t["scale"][2]));
        }

        if (scene.HasComponent<ScriptComponent>(e))
        {
            auto& sc = scene.GetComponent<ScriptComponent>(e);
            sol::table luaInst = scene.GetScriptSystem().GetScriptInstance(e);
            if (!luaInst.valid())
            {
                scene.GetScriptSystem().BindLuaScript(sc, e);
                luaInst = scene.GetScriptSystem().GetScriptInstance(e);
            }

            if (state.contains("lua") && luaInst.valid())
                ScriptUtils::DeserializeLuaInstanceData(state["lua"], luaInst);

            scene.GetScriptSystem().MarkRuntimeInitialized(e);

            sol::state& lua = scene.GetScriptSystem().GetLuaState();
            if (luaInst.valid())
                lua[ac.name] = luaInst;
            else
                lua[ac.name] = Entity(e, &scene);
        }
        else
        {
            sol::state& lua = scene.GetScriptSystem().GetLuaState();
            lua[ac.name] = Entity(e, &scene);
        }

        MarkAutoloadDescendantsReady(scene, e);
    }
}

void SceneManager::FixedUpdate()
{
    GetActiveScene().FixedUpdate();
}

void SceneManager::LateUpdate()
{
    GetActiveScene().LateUpdate();
}

}
