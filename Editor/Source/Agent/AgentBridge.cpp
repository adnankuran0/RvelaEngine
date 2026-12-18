#include "editorpch.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "Agent/AgentBridge.h"
#include "EditorLayer.h"
#include "EditorActions.h"
#include "EditorSelection.h"
#include "Commands/CommandHistory.h"
#include "GUI/EditorConsoleSink.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "Renderer/RenderLayer.h"
#include "Renderer/RenderPipeline.h"
#include "Scene/Scene.h"
#include "Scene/SceneManager.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Entity.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "Scene/Components/SceneTreeComponent.h"

#include <glad/gl.h>
#include <stb/stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace rv {

namespace {

#if defined(_WIN32)
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
void CloseNativeSocket(NativeSocket s) { closesocket(s); }
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidSocket = -1;
void CloseNativeSocket(NativeSocket s) { close(s); }
#endif

std::string SceneStateToString(SceneState state)
{
    switch (state)
    {
    case SceneState::EDIT:  return "EDIT";
    case SceneState::PLAY:  return "PLAY";
    case SceneState::PAUSE: return "PAUSE";
    default:                return "UNKNOWN";
    }
}

std::string LogLevelToString(LogLevel level)
{
    switch (level)
    {
    case LogLevel::Trace:    return "trace";
    case LogLevel::Debug:    return "debug";
    case LogLevel::Info:     return "info";
    case LogLevel::Warn:     return "warn";
    case LogLevel::Error:    return "error";
    case LogLevel::Critical: return "critical";
    case LogLevel::Lua:      return "lua";
    default:                 return "info";
    }
}

std::string ToLowerCopy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

glm::vec3 ReadVec3Param(const nlohmann::json& arr, const glm::vec3& fallback)
{
    if (!arr.is_array() || arr.size() < 3)
        return fallback;
    return glm::vec3(arr[0].get<float>(), arr[1].get<float>(), arr[2].get<float>());
}

entt::entity ResolveEntityFromParams(Scene& scene, const nlohmann::json& params)
{
    if (params.contains("uuid"))
    {
        EntityUUID uuid = 0;
        if (params["uuid"].is_number_unsigned() || params["uuid"].is_number_integer())
            uuid = params["uuid"].get<uint64_t>();
        else if (params["uuid"].is_string())
        {
            try { uuid = std::stoull(params["uuid"].get<std::string>()); }
            catch (...) { uuid = 0; }
        }
        if (uuid != 0)
        {
            entt::entity e = scene.GetEntityByUUID(uuid);
            if (e != entt::null && scene.GetRegistry().valid(e))
                return e;
        }
    }

    if (params.contains("name") && params["name"].is_string())
    {
        Entity found = scene.GetEntityByName(params["name"].get<std::string>());
        if (found.GetHandle() != entt::null && scene.GetRegistry().valid(found.GetHandle()))
            return found.GetHandle();
    }

    return entt::null;
}

nlohmann::json MakeError(const std::string& message)
{
    return nlohmann::json{ { "ok", false }, { "error", message } };
}

nlohmann::json MakeOk(const nlohmann::json& result = nlohmann::json::object())
{
    return nlohmann::json{ { "ok", true }, { "result", result } };
}

} // namespace

AgentBridge::~AgentBridge()
{
    Stop();
}

bool AgentBridge::Start(uint16_t port)
{
    if (m_Running.load(std::memory_order_acquire))
    {
        if (m_Port == port)
            return true;
        Stop();
    }

#if defined(_WIN32)
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        LOG_ERROR("[AgentBridge] WSAStartup failed");
        return false;
    }
#endif

    NativeSocket listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == kInvalidSocket)
    {
        LOG_ERROR("[AgentBridge] Failed to create socket");
#if defined(_WIN32)
        WSACleanup();
#endif
        return false;
    }

    int opt = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
    {
        LOG_ERROR("[AgentBridge] Failed to bind 127.0.0.1:{}", port);
        CloseNativeSocket(listenSock);
#if defined(_WIN32)
        WSACleanup();
#endif
        return false;
    }

    if (listen(listenSock, 4) != 0)
    {
        LOG_ERROR("[AgentBridge] Failed to listen on 127.0.0.1:{}", port);
        CloseNativeSocket(listenSock);
#if defined(_WIN32)
        WSACleanup();
#endif
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(m_SocketMutex);
        m_ListenSocket = static_cast<uintptr_t>(listenSock);
    }

    m_Port = port;
    m_Running.store(true, std::memory_order_release);
    m_ServerThread = std::thread(&AgentBridge::ServerThreadLoop, this);
    LOG_INFO("[AgentBridge] Listening on 127.0.0.1:{}", port);
    return true;
}

void AgentBridge::Stop()
{
    if (!m_Running.exchange(false, std::memory_order_acq_rel))
        return;

    {
        std::lock_guard<std::mutex> lock(m_SocketMutex);
        if (m_ActiveClientSocket != ~static_cast<uintptr_t>(0))
        {
            CloseNativeSocket(static_cast<NativeSocket>(m_ActiveClientSocket));
            m_ActiveClientSocket = ~static_cast<uintptr_t>(0);
        }
        if (m_ListenSocket != ~static_cast<uintptr_t>(0))
        {
            CloseNativeSocket(static_cast<NativeSocket>(m_ListenSocket));
            m_ListenSocket = ~static_cast<uintptr_t>(0);
        }
    }

    if (m_ServerThread.joinable())
        m_ServerThread.join();

    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        while (!m_RequestQueue.empty())
        {
            try
            {
                m_RequestQueue.front()->response.set_value(MakeError("AgentBridge stopped"));
            }
            catch (...) {}
            m_RequestQueue.pop();
        }
    }

#if defined(_WIN32)
    WSACleanup();
#endif
    LOG_INFO("[AgentBridge] Stopped");
}

void AgentBridge::ServerThreadLoop()
{
    while (m_Running.load(std::memory_order_acquire))
    {
        NativeSocket listenSock = kInvalidSocket;
        {
            std::lock_guard<std::mutex> lock(m_SocketMutex);
            if (m_ListenSocket == ~static_cast<uintptr_t>(0))
                break;
            listenSock = static_cast<NativeSocket>(m_ListenSocket);
        }

        sockaddr_in clientAddr{};
#if defined(_WIN32)
        int clientLen = sizeof(clientAddr);
#else
        socklen_t clientLen = sizeof(clientAddr);
#endif
        NativeSocket clientSock = accept(listenSock, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientSock == kInvalidSocket)
        {
            if (!m_Running.load(std::memory_order_acquire))
                break;
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(m_SocketMutex);
            m_ActiveClientSocket = static_cast<uintptr_t>(clientSock);
        }

        HandleClientSocket(static_cast<uintptr_t>(clientSock));

        {
            std::lock_guard<std::mutex> lock(m_SocketMutex);
            if (m_ActiveClientSocket == static_cast<uintptr_t>(clientSock))
            {
                CloseNativeSocket(clientSock);
                m_ActiveClientSocket = ~static_cast<uintptr_t>(0);
            }
        }
    }
}

void AgentBridge::HandleClientSocket(uintptr_t clientSocketHandle)
{
    NativeSocket clientSock = static_cast<NativeSocket>(clientSocketHandle);
    std::string buffer;
    char chunk[4096];

    while (m_Running.load(std::memory_order_acquire))
    {
        int received = recv(clientSock, chunk, sizeof(chunk), 0);
        if (received <= 0)
            break;

        buffer.append(chunk, static_cast<size_t>(received));

        size_t newlinePos = std::string::npos;
        while ((newlinePos = buffer.find('\n')) != std::string::npos)
        {
            std::string line = buffer.substr(0, newlinePos);
            buffer.erase(0, newlinePos + 1);

            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty())
                continue;

            nlohmann::json responseJson;
            try
            {
                nlohmann::json req = nlohmann::json::parse(line);
                std::string method = req.value("method", "");
                nlohmann::json params = req.value("params", nlohmann::json::object());

                if (method.empty())
                    responseJson = MakeError("Missing 'method' field");
                else if (method == "ping")
                    responseJson = MakeOk({ { "status", "ok" }, { "editor", "RvelaEditor" }, { "port", m_Port } });
                else
                    responseJson = EnqueueAndWait(method, params);
            }
            catch (const std::exception& e)
            {
                responseJson = MakeError(std::string("Invalid JSON request: ") + e.what());
            }

            std::string payload = responseJson.dump() + "\n";
            size_t totalSent = 0;
            while (totalSent < payload.size())
            {
                int sent = send(clientSock, payload.data() + totalSent, static_cast<int>(payload.size() - totalSent), 0);
                if (sent <= 0)
                    return;
                totalSent += static_cast<size_t>(sent);
            }
        }
    }
}

nlohmann::json AgentBridge::EnqueueAndWait(const std::string& method, const nlohmann::json& params)
{
    auto req = std::make_shared<PendingRequest>();
    req->method = method;
    req->params = params;
    std::future<nlohmann::json> fut = req->response.get_future();

    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        if (!m_Running.load(std::memory_order_acquire))
            return MakeError("AgentBridge is not running");
        m_RequestQueue.push(req);
    }

    if (fut.wait_for(std::chrono::seconds(15)) != std::future_status::ready)
        return MakeError("Timed out waiting for Editor main thread");

    return fut.get();
}

void AgentBridge::ProcessPendingRequests(Engine* engine, EditorLayer* editorLayer)
{
    std::queue<std::shared_ptr<PendingRequest>> localQueue;
    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        if (m_RequestQueue.empty())
            return;
        std::swap(localQueue, m_RequestQueue);
    }

    while (!localQueue.empty())
    {
        auto req = std::move(localQueue.front());
        localQueue.pop();

        nlohmann::json res;
        try
        {
            res = DispatchRequest(engine, editorLayer, req->method, req->params);
        }
        catch (const std::exception& e)
        {
            res = MakeError(std::string("Unhandled exception: ") + e.what());
        }
        catch (...)
        {
            res = MakeError("Unknown exception while dispatching request");
        }

        try
        {
            req->response.set_value(std::move(res));
        }
        catch (...) {}
    }
}

nlohmann::json AgentBridge::DispatchRequest(Engine* engine, EditorLayer* editorLayer, const std::string& method, const nlohmann::json& params)
{
    if (!engine)
        return MakeError("Engine pointer is null");

    if (method == "get_project_info")
    {
        bool loaded = ProjectManager::IsProjectLoaded();
        nlohmann::json result = {
            { "project_loaded", loaded },
            { "launcher_mode", !loaded },
        };

        if (loaded)
        {
            auto proj = ProjectManager::GetActiveProject();
            result["project_name"] = proj ? proj->name : "";
            result["project_path"] = ProjectManager::GetProjectPath().generic_string();
            result["asset_directory"] = ProjectManager::GetAssetDirectory().generic_string();
            if (proj)
                result["start_scene"] = proj->GetSettings().startScene;
        }

        Scene& scene = engine->GetActiveScene();
        result["scene"] = {
            { "name", scene.GetName() },
            { "path", scene.GetPath() },
            { "state", SceneStateToString(scene.GetState()) },
            { "is_dirty", scene.IsDirty() }
        };
        return MakeOk(result);
    }

    if (method == "open_project")
    {
        std::string path = params.value("path", "");
        if (path.empty())
            return MakeError("Missing 'path' parameter");
        if (!editorLayer)
            return MakeError("EditorLayer is unavailable");
        if (!editorLayer->OpenProject(path))
            return MakeError("Failed to open project: " + path);
        return MakeOk({ { "opened", path } });
    }

    if (method == "list_scenes")
    {
        if (!ProjectManager::IsProjectLoaded())
            return MakeError("No project is currently loaded");

        std::filesystem::path assetDir = ProjectManager::GetAssetDirectory();
        nlohmann::json scenes = nlohmann::json::array();
        std::error_code ec;
        if (std::filesystem::exists(assetDir, ec))
        {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(assetDir, ec))
            {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".rscene")
                {
                    std::filesystem::path rel = std::filesystem::relative(entry.path(), assetDir, ec);
                    scenes.push_back({
                        { "name", entry.path().stem().string() },
                        { "path", entry.path().generic_string() },
                        { "relative_path", ec ? entry.path().generic_string() : rel.generic_string() }
                    });
                }
            }
        }
        return MakeOk({ { "scenes", scenes } });
    }

    if (method == "open_scene")
    {
        std::string path = params.value("path", "");
        if (path.empty())
            return MakeError("Missing 'path' parameter");

        if (engine->GetActiveScene().GetState() != SceneState::EDIT)
            return MakeError("Cannot open scene while not in EDIT mode (stop Play Mode first)");

        std::filesystem::path targetPath(path);
        if (targetPath.is_relative() && ProjectManager::IsProjectLoaded())
        {
            std::filesystem::path underAssets = ProjectManager::GetAssetDirectory() / targetPath;
            if (std::filesystem::exists(underAssets))
                targetPath = underAssets;
            else
            {
                std::filesystem::path underProject = ProjectManager::GetProjectPath() / targetPath;
                if (std::filesystem::exists(underProject))
                    targetPath = underProject;
            }
        }

        CommandHistory::Get().Clear();
        EditorSelection::Get().Clear();
        if (!engine->GetSceneManager().LoadScene(targetPath.string()))
            return MakeError("Failed to load scene: " + targetPath.generic_string());

        return MakeOk({
            { "path", engine->GetActiveScene().GetPath() },
            { "name", engine->GetActiveScene().GetName() }
        });
    }

    if (method == "save_scene")
    {
        if (engine->GetActiveScene().GetState() != SceneState::EDIT)
            return MakeError("Scene can only be saved in EDIT mode");
        if (engine->GetActiveScene().GetPath().empty())
            return MakeError("Active scene has no path yet; save it in the Editor first");

        if (!EditorActions::SaveScene(*engine))
            return MakeError("Failed to save active scene");
        return MakeOk({ { "saved", engine->GetActiveScene().GetPath() } });
    }

    if (method == "list_assets")
    {
        if (!ProjectManager::IsProjectLoaded())
            return MakeError("No project is currently loaded");

        std::filesystem::path baseDir = ProjectManager::GetAssetDirectory();
        std::string subDir = params.value("directory", "");
        if (!subDir.empty())
        {
            std::filesystem::path candidate = std::filesystem::path(subDir).is_absolute()
                ? std::filesystem::path(subDir)
                : (baseDir / subDir);
            baseDir = candidate;
        }

        std::string extFilter = ToLowerCopy(params.value("extension", ""));
        if (!extFilter.empty() && extFilter[0] != '.')
            extFilter = "." + extFilter;

        std::error_code ec;
        if (!std::filesystem::exists(baseDir, ec))
            return MakeError("Directory does not exist: " + baseDir.generic_string());

        nlohmann::json assets = nlohmann::json::array();
        std::filesystem::path assetRoot = ProjectManager::GetAssetDirectory();
        for (const auto& entry : std::filesystem::recursive_directory_iterator(baseDir, ec))
        {
            if (!entry.is_regular_file(ec))
                continue;
            std::string ext = ToLowerCopy(entry.path().extension().string());
            if (ext == ".rmeta" || ext == ".meta")
                continue;
            if (!extFilter.empty() && ext != extFilter)
                continue;

            std::filesystem::path rel = std::filesystem::relative(entry.path(), assetRoot, ec);
            assets.push_back({
                { "name", entry.path().filename().string() },
                { "extension", ext },
                { "path", entry.path().generic_string() },
                { "relative_path", ec ? entry.path().generic_string() : rel.generic_string() }
            });
        }
        return MakeOk({ { "assets", assets } });
    }

    if (method == "list_entities")
    {
        Scene& scene = engine->GetActiveScene();
        auto& reg = scene.GetRegistry();
        entt::entity root = scene.GetRootEntity();
        nlohmann::json entities = nlohmann::json::array();

        auto view = reg.view<UUIDComponent>();
        for (entt::entity e : view)
        {
            if (e == root)
                continue;

            EntityUUID uuid = view.get<UUIDComponent>(e).uuid;
            std::string name = scene.HasComponent<TagComponent>(e)
                ? scene.GetComponent<TagComponent>(e).tag
                : ("Entity_" + std::to_string(uuid));

            EntityUUID parentUuid = 0;
            bool isActive = true;
            if (scene.HasComponent<SceneTreeComponent>(e))
            {
                const auto& tree = scene.GetComponent<SceneTreeComponent>(e);
                isActive = tree.isSelfActive;
                if (tree.parent != entt::null && tree.parent != root && reg.valid(tree.parent) && scene.HasComponent<UUIDComponent>(tree.parent))
                    parentUuid = scene.GetComponent<UUIDComponent>(tree.parent).uuid;
            }

            nlohmann::json serialized = SceneSerializer::SerializeEntity(scene, e, false);
            nlohmann::json componentNames = nlohmann::json::array();
            for (auto& [key, val] : serialized.items())
            {
                if (key == "UUID" || key == "Tag" || key == "ParentUUID" || key == "IsActive")
                    continue;
                componentNames.push_back(key);
            }

            entities.push_back({
                { "uuid", uuid },
                { "name", name },
                { "parent_uuid", parentUuid },
                { "is_active", isActive },
                { "components", componentNames }
            });
        }
        return MakeOk({ { "entities", entities } });
    }

    if (method == "get_entity")
    {
        Scene& scene = engine->GetActiveScene();
        entt::entity e = ResolveEntityFromParams(scene, params);
        if (e == entt::null)
            return MakeError("Entity not found");

        nlohmann::json data = SceneSerializer::SerializeEntity(scene, e, false);
        if (scene.HasComponent<TransformComponent>(e))
        {
            const auto& tc = scene.GetComponent<TransformComponent>(e);
            const auto& pos = tc.GetPosition();
            const auto& rot = tc.GetEulerRotation();
            const auto& scl = tc.GetScale();
            data["transform_summary"] = {
                { "position", { pos.x, pos.y, pos.z } },
                { "rotation", { rot.x, rot.y, rot.z } },
                { "scale",    { scl.x, scl.y, scl.z } }
            };
        }
        return MakeOk(data);
    }

    if (method == "create_entity")
    {
        Scene& scene = engine->GetActiveScene();
        std::string name = params.value("name", "New Entity");
        Entity ent = scene.CreateEntity(name);
        entt::entity handle = ent.GetHandle();

        if (params.contains("parent_uuid"))
        {
            entt::entity parent = ResolveEntityFromParams(scene, { { "uuid", params["parent_uuid"] } });
            if (parent != entt::null)
                scene.SetParentKeepLocal(handle, parent);
        }

        if (scene.HasComponent<TransformComponent>(handle))
        {
            auto& tc = scene.GetComponent<TransformComponent>(handle);
            if (params.contains("position"))
                tc.SetPosition(ReadVec3Param(params["position"], tc.GetPosition()));
            if (params.contains("rotation"))
                tc.SetEulerRotation(ReadVec3Param(params["rotation"], tc.GetEulerRotation()));
            if (params.contains("scale"))
                tc.SetScale(ReadVec3Param(params["scale"], tc.GetScale()));
        }

        scene.SetDirty(true);
        EntityUUID uuid = scene.HasComponent<UUIDComponent>(handle) ? scene.GetComponent<UUIDComponent>(handle).uuid : 0;
        return MakeOk({ { "uuid", uuid }, { "name", name } });
    }

    if (method == "delete_entity")
    {
        Scene& scene = engine->GetActiveScene();
        entt::entity e = ResolveEntityFromParams(scene, params);
        if (e == entt::null)
            return MakeError("Entity not found");
        if (e == scene.GetRootEntity())
            return MakeError("Cannot delete scene root entity");

        EntityUUID uuid = scene.HasComponent<UUIDComponent>(e) ? scene.GetComponent<UUIDComponent>(e).uuid : 0;
        scene.DestroyEntity(e);
        scene.SetDirty(true);
        return MakeOk({ { "deleted_uuid", uuid } });
    }

    if (method == "set_transform")
    {
        Scene& scene = engine->GetActiveScene();
        entt::entity e = ResolveEntityFromParams(scene, params);
        if (e == entt::null)
            return MakeError("Entity not found");
        if (!scene.HasComponent<TransformComponent>(e))
            return MakeError("Entity has no TransformComponent");

        auto& tc = scene.GetComponent<TransformComponent>(e);
        if (params.contains("position"))
            tc.SetPosition(ReadVec3Param(params["position"], tc.GetPosition()));
        if (params.contains("rotation"))
            tc.SetEulerRotation(ReadVec3Param(params["rotation"], tc.GetEulerRotation()));
        if (params.contains("scale"))
            tc.SetScale(ReadVec3Param(params["scale"], tc.GetScale()));

        scene.SetDirty(true);
        const auto& pos = tc.GetPosition();
        const auto& rot = tc.GetEulerRotation();
        const auto& scl = tc.GetScale();
        return MakeOk({
            { "position", { pos.x, pos.y, pos.z } },
            { "rotation", { rot.x, rot.y, rot.z } },
            { "scale",    { scl.x, scl.y, scl.z } }
        });
    }

    if (method == "play_mode")
    {
        std::string action = ToLowerCopy(params.value("action", ""));
        if (action == "play")
            EditorActions::PlayScene(*engine);
        else if (action == "pause")
            EditorActions::PauseScene(*engine);
        else if (action == "stop")
            EditorActions::StopScene(*engine);
        else
            return MakeError("Invalid 'action' (expected 'play', 'pause', or 'stop')");

        return MakeOk({ { "state", SceneStateToString(engine->GetActiveScene().GetState()) } });
    }

    if (method == "get_logs")
    {
        size_t limit = params.value("limit", static_cast<size_t>(100));
        std::string levelFilter = ToLowerCopy(params.value("level", ""));
        bool clearAfter = params.value("clear", false);

        auto& sink = EditorConsoleSink::Get();
        nlohmann::json counts = {
            { "info",  sink.GetInfoCount() },
            { "warn",  sink.GetWarnCount() },
            { "error", sink.GetErrorCount() },
            { "lua",   sink.GetLuaCount() }
        };

        std::vector<nlohmann::json> collected;
        sink.ForEachMessage([&](const std::deque<LogMessage>& msgs) {
            for (const auto& msg : msgs)
            {
                std::string lvl = LogLevelToString(msg.level);
                if (!levelFilter.empty() && lvl != levelFilter)
                    continue;
                collected.push_back({
                    { "level", lvl },
                    { "text",  msg.text },
                    { "count", msg.count }
                });
            }
        });

        if (collected.size() > limit)
            collected.erase(collected.begin(), collected.end() - static_cast<std::ptrdiff_t>(limit));

        if (clearAfter)
            sink.Clear();

        return MakeOk({
            { "counts", counts },
            { "messages", collected }
        });
    }

    if (method == "capture_screenshot")
    {
        GLuint texId = engine->GetRenderLayer().GetRenderPipeline().GetFinalTexture();
        if (texId == 0)
            return MakeError("Viewport render texture is not ready (texture ID 0)");

        GLint prevTex = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glBindTexture(GL_TEXTURE_2D, texId);

        GLint width = 0;
        GLint height = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);

        if (width <= 0 || height <= 0)
        {
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));
            return MakeError("Viewport texture has invalid dimensions");
        }

        std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        GLint prevPack = 4;
        glGetIntegerv(GL_PACK_ALIGNMENT, &prevPack);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_PACK_ALIGNMENT, prevPack);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));

        std::filesystem::path outPath;
        std::string requestedPath = params.value("output_path", "");
        if (!requestedPath.empty())
        {
            outPath = requestedPath;
        }
        else if (ProjectManager::IsProjectLoaded())
        {
            outPath = ProjectManager::GetProjectPath() / "Temp" / "agent_screenshot.png";
        }
        else
        {
            outPath = std::filesystem::temp_directory_path() / "rvela_agent_screenshot.png";
        }

        std::error_code ec;
        if (outPath.has_parent_path())
            std::filesystem::create_directories(outPath.parent_path(), ec);

        stbi_flip_vertically_on_write(1);
        int ok = stbi_write_png(outPath.string().c_str(), width, height, 4, pixels.data(), width * 4);
        stbi_flip_vertically_on_write(0);

        if (!ok)
            return MakeError("Failed to write screenshot PNG to: " + outPath.generic_string());

        return MakeOk({
            { "path", std::filesystem::absolute(outPath, ec).generic_string() },
            { "width", width },
            { "height", height }
        });
    }

    return MakeError("Unknown method: " + method);
}

} // namespace rv
