#pragma once
#include "Core/Ref.h"
#include "Asset/Asset.h"
#include "Asset/AssetUUID.h"
#include "tsl/robin_map.h"
#include <cassert>
#include <string>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <vector>

namespace rv {

class AssetRegistry;
class IAssetLoader;
class TextureAsset;

enum class AssetEventType : uint8_t
{
    Loaded = 0,
    Reloaded,
    Unloaded
};

using AssetEventCallback = std::function<void(const AssetUUID&, AssetEventType)>;

class AssetManager
{
public:
    static AssetManager& Get();

    void Init(AssetRegistry& db);
    void Shutdown();

    AssetRegistry& GetRegistry() { assert(m_Registry); return *m_Registry; }

    void RegisterLoader(std::unique_ptr<IAssetLoader> loader);

    uint64_t Subscribe(AssetEventCallback callback);
    void Unsubscribe(uint64_t handle);

    template<typename T>
    Ref<T> GetAssetIfLoaded(const AssetUUID& uuid) const
    {
        return DynamicCast<T>(GetAssetIfLoadedInternal(uuid));
    }

    template<typename T>
    Ref<T> GetAsset(const AssetUUID& uuid)
    {
        return DynamicCast<T>(GetAssetInternal(uuid));
    }

    template<typename T>
    std::future<Ref<T>> LoadAssetAsync(const AssetUUID& uuid, std::function<void(Ref<T>)> onComplete = nullptr)
    {
        auto promise = std::make_shared<std::promise<Ref<T>>>();
        auto future = promise->get_future();

        if (auto loaded = GetAssetIfLoaded<T>(uuid))
        {
            if (onComplete)
                onComplete(loaded);
            promise->set_value(loaded);
            return future;
        }

        LoadAssetAsyncInternal(uuid, [promise, onComplete = std::move(onComplete)](Ref<Asset> baseAsset) {
            Ref<T> typed = DynamicCast<T>(baseAsset);
            if (onComplete)
                onComplete(typed);
            promise->set_value(typed);
        });

        return future;
    }

    bool IsLoading(const AssetUUID& uuid) const;

    void Unload(const AssetUUID& uuid);
    void Reload(const AssetUUID& uuid);
    bool ReloadTextureCPUData(const Ref<TextureAsset>& asset);
    void UnloadAll();
    void UnloadUnusedAssets();

private:
    AssetManager();
    ~AssetManager();
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    void StartWorkers(size_t count);
    void StopWorkers();
    void WorkerLoop();

    Ref<Asset> GetAssetIfLoadedInternal(const AssetUUID& uuid) const;
    Ref<Asset> GetAssetInternal(const AssetUUID& uuid);
    Ref<Asset> LoadFromDiskInternal(const AssetUUID& uuid);
    void LoadAssetAsyncInternal(const AssetUUID& uuid, std::function<void(Ref<Asset>)> onComplete);
    void NotifySubscribers(const AssetUUID& uuid, AssetEventType type);
    IAssetLoader* FindLoader(const std::string& ext) const;

    struct PendingLoad
    {
        std::shared_future<Ref<Asset>> future;
    };

    mutable std::shared_mutex m_AssetMutex;
    AssetRegistry* m_Registry = nullptr;
    tsl::robin_map<AssetUUID, WeakRef<Asset>> m_LoadedAssets;
    tsl::robin_map<AssetUUID, std::shared_future<Ref<Asset>>> m_PendingLoads;
    std::vector<std::unique_ptr<IAssetLoader>> m_Loaders;

    mutable std::mutex m_EventMutex;
    uint64_t m_NextSubscriberHandle = 1;
    std::vector<std::pair<uint64_t, AssetEventCallback>> m_Subscribers;

    std::mutex m_QueueMutex;
    std::condition_variable m_QueueCV;
    std::deque<std::function<void()>> m_TaskQueue;
    std::vector<std::thread> m_Workers;
    std::atomic<bool> m_StopWorkers{ false };
};

}
