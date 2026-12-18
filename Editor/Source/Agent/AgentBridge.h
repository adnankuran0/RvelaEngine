#pragma once

#include <atomic>
#include <cstdint>
#include <future>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <nlohmann/json.hpp>

namespace rv {

class Engine;
class EditorLayer;

class AgentBridge
{
public:
    static constexpr uint16_t DEFAULT_PORT = 47777;

    AgentBridge() = default;
    ~AgentBridge();

    AgentBridge(const AgentBridge&) = delete;
    AgentBridge& operator=(const AgentBridge&) = delete;

    bool Start(uint16_t port = DEFAULT_PORT);
    void Stop();

    bool IsRunning() const noexcept { return m_Running.load(std::memory_order_acquire); }
    uint16_t GetPort() const noexcept { return m_Port; }

    void ProcessPendingRequests(Engine* engine, EditorLayer* editorLayer);

private:
    struct PendingRequest
    {
        std::string method;
        nlohmann::json params;
        std::promise<nlohmann::json> response;
    };

    void ServerThreadLoop();
    void HandleClientSocket(uintptr_t clientSocket);
    nlohmann::json EnqueueAndWait(const std::string& method, const nlohmann::json& params);
    nlohmann::json DispatchRequest(Engine* engine, EditorLayer* editorLayer, const std::string& method, const nlohmann::json& params);

    std::atomic<bool> m_Running{ false };
    uint16_t m_Port = DEFAULT_PORT;
    std::thread m_ServerThread;
    uintptr_t m_ListenSocket = ~static_cast<uintptr_t>(0);
    uintptr_t m_ActiveClientSocket = ~static_cast<uintptr_t>(0);
    std::mutex m_SocketMutex;

    std::mutex m_QueueMutex;
    std::queue<std::shared_ptr<PendingRequest>> m_RequestQueue;
};

} // namespace rv
