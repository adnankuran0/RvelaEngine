#include "rvelapch.h"
#include "AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Asset/IAssetLoader.h"
#include "Core/Log.h"
#include "Core/VFS.h"
#include "Core/ProjectManager.h"
#include "Asset/Loaders/PrefabLoader.h"
#include "Asset/Loaders/MaterialLoader.h"
#include "Asset/Loaders/MeshLoader.h"
#include "Asset/Loaders/SceneLoader.h"
#include "Asset/Loaders/TextureLoader.h"
#include "Asset/Loaders/ScriptLoader.h"
#include "Asset/Loaders/AudioClipLoader.h"
#include "Asset/Loaders/AnimationLibraryLoader.h"
#include "Asset/Loaders/AnimationTreeLoader.h"
#include "Asset/Loaders/SkeletalMeshLoader.h"
#include "Asset/Loaders/SkeletonLoader.h"
#include "Asset/Loaders/ShaderLoader.h"
#include "Asset/Loaders/TerrainLoader.h"
#include "Asset/Types/TextureAsset.h"
#include "Asset/Types/MeshAsset.h"
#include "Asset/Types/SkeletalMeshAsset.h"
#include "Asset/Types/MaterialAsset.h"
#include "Asset/Types/ShaderAsset.h"
#include "Asset/Types/AudioClipAsset.h"
#include "Asset/Types/TerrainAsset.h"
#include <algorithm>

using namespace rv;

AssetManager& AssetManager::Get()
{
    static AssetManager instance;
    return instance;
}

AssetManager::AssetManager() = default;

AssetManager::~AssetManager()
{
    StopWorkers();
}

void AssetManager::Init(AssetRegistry& registry)
{
    m_Registry = &registry;

    {
        std::unique_lock<std::shared_mutex> lock(m_AssetMutex);
        m_Loaders.clear();
    }

    RegisterLoader(std::make_unique<PrefabLoader>());
    RegisterLoader(std::make_unique<MaterialLoader>());
    RegisterLoader(std::make_unique<ShaderLoader>());
    RegisterLoader(std::make_unique<MeshLoader>());
    RegisterLoader(std::make_unique<SceneLoader>());
    RegisterLoader(std::make_unique<TextureLoader>());
    RegisterLoader(std::make_unique<ScriptLoader>());
    RegisterLoader(std::make_unique<AudioClipLoader>());
    RegisterLoader(std::make_unique<AnimationLibraryLoader>());
    RegisterLoader(std::make_unique<AnimationTreeLoader>());
    RegisterLoader(std::make_unique<SkeletalMeshLoader>());
    RegisterLoader(std::make_unique<SkeletonLoader>());
    RegisterLoader(std::make_unique<TerrainLoader>());

    if (VFS::Get().IsMounted())
    {
        m_Registry->ScanFromVFS();
    }
    else if (ProjectManager::IsProjectLoaded())
    {
        m_Registry->Scan(ProjectManager::GetAssetDirectory());
    }

    size_t hw = std::thread::hardware_concurrency();
    size_t workerCount = std::clamp<size_t>(hw / 2, 2, 4);
    StartWorkers(workerCount);
}

void AssetManager::Shutdown()
{
    StopWorkers();
    UnloadAll();
}

void AssetManager::StartWorkers(size_t count)
{
    if (!m_Workers.empty())
        return;

    m_StopWorkers.store(false, std::memory_order_release);
    m_Workers.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        m_Workers.emplace_back(&AssetManager::WorkerLoop, this);
    }
}

void AssetManager::StopWorkers()
{
    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        m_StopWorkers.store(true, std::memory_order_release);
    }
    m_QueueCV.notify_all();

    for (auto& t : m_Workers)
    {
        if (t.joinable())
            t.join();
    }
    m_Workers.clear();

    std::lock_guard<std::mutex> lock(m_QueueMutex);
    m_TaskQueue.clear();
}

void AssetManager::WorkerLoop()
{
    while (true)
    {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(m_QueueMutex);
            m_QueueCV.wait(lock, [this]() {
                return m_StopWorkers.load(std::memory_order_acquire) || !m_TaskQueue.empty();
            });

            if (m_StopWorkers.load(std::memory_order_acquire) && m_TaskQueue.empty())
                return;

            task = std::move(m_TaskQueue.front());
            m_TaskQueue.pop_front();
        }

        if (task)
            task();
    }
}

void AssetManager::RegisterLoader(std::unique_ptr<IAssetLoader> loader)
{
    std::unique_lock<std::shared_mutex> lock(m_AssetMutex);
    m_Loaders.push_back(std::move(loader));
}

uint64_t AssetManager::Subscribe(AssetEventCallback callback)
{
    std::lock_guard<std::mutex> lock(m_EventMutex);
    uint64_t handle = m_NextSubscriberHandle++;
    m_Subscribers.emplace_back(handle, std::move(callback));
    return handle;
}

void AssetManager::Unsubscribe(uint64_t handle)
{
    std::lock_guard<std::mutex> lock(m_EventMutex);
    m_Subscribers.erase(
        std::remove_if(m_Subscribers.begin(), m_Subscribers.end(),
            [handle](const auto& pair) { return pair.first == handle; }),
        m_Subscribers.end());
}

void AssetManager::NotifySubscribers(const AssetUUID& uuid, AssetEventType type)
{
    std::vector<AssetEventCallback> callbacks;
    {
        std::lock_guard<std::mutex> lock(m_EventMutex);
        callbacks.reserve(m_Subscribers.size());
        for (const auto& [handle, cb] : m_Subscribers)
            callbacks.push_back(cb);
    }
    for (const auto& cb : callbacks)
    {
        if (cb)
            cb(uuid, type);
    }
}

Ref<Asset> AssetManager::GetAssetIfLoadedInternal(const AssetUUID& uuid) const
{
    if (!uuid.IsValid()) return nullptr;
    std::shared_lock<std::shared_mutex> readLock(m_AssetMutex);
    auto it = m_LoadedAssets.find(uuid);
    if (it != m_LoadedAssets.end())
        return it->second.Lock();
    return nullptr;
}

bool AssetManager::IsLoading(const AssetUUID& uuid) const
{
    std::shared_lock<std::shared_mutex> readLock(m_AssetMutex);
    return m_PendingLoads.find(uuid) != m_PendingLoads.end();
}

Ref<Asset> AssetManager::LoadFromDiskInternal(const AssetUUID& uuid)
{
    if (!m_Registry) return nullptr;

    if (!m_Registry->Exists(uuid))
    {
        return nullptr;
    }

    auto path = m_Registry->GetPath(uuid);
    if (path.empty())
    {
        LOG_ERROR("No path for UUID: {}", uuid.ToString());
        return nullptr;
    }

    auto ext = path.extension().string();
    IAssetLoader* loader = FindLoader(ext);
    if (!loader)
    {
        static const char* candidateExtensions[] = { ".rtex", ".rmesh", ".rskmesh" };
        for (const char* candidateExt : candidateExtensions)
        {
            auto cachePath = m_Registry->GetCacheDir() / (uuid.ToString() + candidateExt);
            if ((VFS::Get().IsMounted() && VFS::Get().FileExists(cachePath.generic_string())) ||
                std::filesystem::exists(cachePath))
            {
                loader = FindLoader(candidateExt);
                if (loader)
                {
                    path = cachePath;
                    ext = candidateExt;
                    break;
                }
            }
        }
    }

    if (!loader)
    {
        LOG_ERROR("No loader for extension '{}' (uuid: {})", ext, uuid.ToString());
        return nullptr;
    }

    auto meta = m_Registry->GetMeta(uuid);
    Ref<Asset> asset = nullptr;
    if (VFS::Get().IsMounted())
    {
        std::vector<uint8_t> buffer;
        std::string vfsPath = path.generic_string();
        if (VFS::Get().ReadFile(vfsPath, buffer))
        {
            asset = loader->LoadFromMemory(buffer.data(), buffer.size(), meta);
        }
        else if (vfsPath.rfind("Assets/", 0) != 0 && VFS::Get().ReadFile("Assets/" + vfsPath, buffer))
        {
            asset = loader->LoadFromMemory(buffer.data(), buffer.size(), meta);
        }
    }
    if (!asset)
    {
        asset = loader->Load(path, meta);
    }

    return asset;
}

Ref<Asset> AssetManager::GetAssetInternal(const AssetUUID& uuid)
{
    if (!m_Registry || !uuid.IsValid()) return nullptr;

    std::shared_future<Ref<Asset>> existingFuture;
    {
        std::shared_lock<std::shared_mutex> readLock(m_AssetMutex);
        auto it = m_LoadedAssets.find(uuid);
        if (it != m_LoadedAssets.end())
        {
            if (auto asset = it->second.Lock())
                return asset;
        }
        auto pendingIt = m_PendingLoads.find(uuid);
        if (pendingIt != m_PendingLoads.end())
        {
            existingFuture = pendingIt->second;
        }
    }

    if (existingFuture.valid())
    {
        return existingFuture.get();
    }

    Ref<Asset> asset = LoadFromDiskInternal(uuid);

    bool newlyInserted = false;
    {
        std::unique_lock<std::shared_mutex> writeLock(m_AssetMutex);
        auto it = m_LoadedAssets.find(uuid);
        if (it != m_LoadedAssets.end())
        {
            if (auto existing = it->second.Lock())
                return existing;
        }

        if (asset)
        {
            m_LoadedAssets[uuid] = WeakRef<Asset>(asset);
            newlyInserted = true;
        }
        else if (it != m_LoadedAssets.end())
        {
            m_LoadedAssets.erase(it);
        }
    }

    if (newlyInserted)
        NotifySubscribers(uuid, AssetEventType::Loaded);

    return asset;
}

void AssetManager::LoadAssetAsyncInternal(const AssetUUID& uuid, std::function<void(Ref<Asset>)> onComplete)
{
    if (!m_Registry || !uuid.IsValid())
    {
        if (onComplete)
            onComplete(nullptr);
        return;
    }

    std::shared_future<Ref<Asset>> pendingFuture;
    bool shouldDispatch = false;
    std::shared_ptr<std::promise<Ref<Asset>>> sharedPromise;

    {
        std::unique_lock<std::shared_mutex> writeLock(m_AssetMutex);
        auto it = m_LoadedAssets.find(uuid);
        if (it != m_LoadedAssets.end())
        {
            if (auto asset = it->second.Lock())
            {
                writeLock.unlock();
                if (onComplete)
                    onComplete(asset);
                return;
            }
        }

        auto pendingIt = m_PendingLoads.find(uuid);
        if (pendingIt != m_PendingLoads.end())
        {
            pendingFuture = pendingIt->second;
        }
        else
        {
            sharedPromise = std::make_shared<std::promise<Ref<Asset>>>();
            pendingFuture = sharedPromise->get_future().share();
            m_PendingLoads[uuid] = pendingFuture;
            shouldDispatch = true;
        }
    }

    if (shouldDispatch)
    {
        if (m_Workers.empty())
            StartWorkers(2);

        {
            std::lock_guard<std::mutex> qLock(m_QueueMutex);
            m_TaskQueue.emplace_back([this, uuid, sharedPromise, onComplete = std::move(onComplete)]() mutable {
                Ref<Asset> loaded = LoadFromDiskInternal(uuid);
                bool newlyInserted = false;
                {
                    std::unique_lock<std::shared_mutex> writeLock(m_AssetMutex);
                    m_PendingLoads.erase(uuid);
                    if (loaded)
                    {
                        auto it = m_LoadedAssets.find(uuid);
                        if (it != m_LoadedAssets.end())
                        {
                            if (auto existing = it->second.Lock())
                                loaded = existing;
                            else
                            {
                                m_LoadedAssets[uuid] = WeakRef<Asset>(loaded);
                                newlyInserted = true;
                            }
                        }
                        else
                        {
                            m_LoadedAssets[uuid] = WeakRef<Asset>(loaded);
                            newlyInserted = true;
                        }
                    }
                }

                if (newlyInserted)
                    NotifySubscribers(uuid, AssetEventType::Loaded);

                sharedPromise->set_value(loaded);
                if (onComplete)
                    onComplete(loaded);
            });
        }
        m_QueueCV.notify_one();
    }
    else if (onComplete)
    {
        std::lock_guard<std::mutex> qLock(m_QueueMutex);
        m_TaskQueue.emplace_back([pendingFuture, onComplete = std::move(onComplete)]() mutable {
            onComplete(pendingFuture.get());
        });
        m_QueueCV.notify_one();
    }
}

void AssetManager::Unload(const AssetUUID& uuid)
{
    bool removed = false;
    {
        std::unique_lock<std::shared_mutex> lock(m_AssetMutex);
        auto it = m_LoadedAssets.find(uuid);
        if (it != m_LoadedAssets.end())
        {
            m_LoadedAssets.erase(it);
            removed = true;
        }
    }
    if (removed)
        NotifySubscribers(uuid, AssetEventType::Unloaded);
}

void AssetManager::Reload(const AssetUUID& uuid)
{
    Ref<Asset> existingAsset = nullptr;
    {
        std::shared_lock<std::shared_mutex> lock(m_AssetMutex);
        if (!m_Registry || !m_Registry->Exists(uuid)) return;

        auto it = m_LoadedAssets.find(uuid);
        if (it == m_LoadedAssets.end())
        {
            lock.unlock();
            NotifySubscribers(uuid, AssetEventType::Reloaded);
            return;
        }

        existingAsset = it->second.Lock();
    }

    if (!existingAsset)
    {
        {
            std::unique_lock<std::shared_mutex> lock(m_AssetMutex);
            m_LoadedAssets.erase(uuid);
        }
        NotifySubscribers(uuid, AssetEventType::Unloaded);
        return;
    }

    Ref<Asset> reloaded = LoadFromDiskInternal(uuid);
    if (!reloaded)
    {
        LOG_ERROR("Failed to reload asset: {}", uuid.ToString());
        return;
    }

    if (auto texAsset = DynamicCast<TextureAsset>(existingAsset))
    {
        if (auto newTexAsset = DynamicCast<TextureAsset>(reloaded))
        {
            texAsset->m_Width = newTexAsset->m_Width;
            texAsset->m_Height = newTexAsset->m_Height;
            texAsset->m_MipCount = newTexAsset->m_MipCount;
            texAsset->m_Format = newTexAsset->m_Format;
            texAsset->m_SRGB = newTexAsset->m_SRGB;
            texAsset->m_Pixels = std::move(newTexAsset->m_Pixels);
        }
    }
    else if (auto meshAsset = DynamicCast<MeshAsset>(existingAsset))
    {
        if (auto newMeshAsset = DynamicCast<MeshAsset>(reloaded))
            meshAsset->CopyFrom(*newMeshAsset);
    }
    else if (auto skelMeshAsset = DynamicCast<SkeletalMeshAsset>(existingAsset))
    {
        if (auto newSkelMeshAsset = DynamicCast<SkeletalMeshAsset>(reloaded))
            skelMeshAsset->CopyFrom(*newSkelMeshAsset);
    }
    else if (auto matAsset = DynamicCast<MaterialAsset>(existingAsset))
    {
        if (auto newMatAsset = DynamicCast<MaterialAsset>(reloaded))
            *matAsset = *newMatAsset;
    }
    else if (auto shaderAsset = DynamicCast<ShaderAsset>(existingAsset))
    {
        if (auto newShader = DynamicCast<ShaderAsset>(reloaded))
        {
            shaderAsset->filePath = std::move(newShader->filePath);
            shaderAsset->lastWriteTime = newShader->lastWriteTime;
            shaderAsset->source = std::move(newShader->source);
            shaderAsset->BumpVersion();
        }
    }
    else if (auto audioAsset = DynamicCast<AudioClipAsset>(existingAsset))
    {
        if (auto newAudio = DynamicCast<AudioClipAsset>(reloaded))
            audioAsset->CopyFrom(*newAudio);
    }
    else if (auto terrainAsset = DynamicCast<TerrainAsset>(existingAsset))
    {
        if (auto newTerrain = DynamicCast<TerrainAsset>(reloaded))
            terrainAsset->CopyFrom(*newTerrain);
    }

    NotifySubscribers(uuid, AssetEventType::Reloaded);
}

bool AssetManager::ReloadTextureCPUData(const Ref<TextureAsset>& asset)
{
    if (!asset || !asset->GetUUID().IsValid())
        return false;

    Ref<Asset> reloaded = LoadFromDiskInternal(asset->GetUUID());
    auto newTex = DynamicCast<TextureAsset>(reloaded);
    if (!newTex || !newTex->HasCPUData())
        return false;

    asset->m_Width = newTex->m_Width;
    asset->m_Height = newTex->m_Height;
    asset->m_MipCount = newTex->m_MipCount;
    asset->m_Format = newTex->m_Format;
    asset->m_SRGB = newTex->m_SRGB;
    asset->m_Pixels = std::move(newTex->m_Pixels);
    return true;
}

void AssetManager::UnloadAll()
{
    std::vector<AssetUUID> allIds;
    {
        std::unique_lock<std::shared_mutex> lock(m_AssetMutex);
        allIds.reserve(m_LoadedAssets.size());
        for (const auto& [uuid, ref] : m_LoadedAssets)
            allIds.push_back(uuid);
        m_LoadedAssets.clear();
    }
    for (const auto& uuid : allIds)
        NotifySubscribers(uuid, AssetEventType::Unloaded);
}

void AssetManager::UnloadUnusedAssets()
{
    std::vector<AssetUUID> unused;
    {
        std::unique_lock<std::shared_mutex> lock(m_AssetMutex);
        for (auto it = m_LoadedAssets.begin(); it != m_LoadedAssets.end(); )
        {
            if (it->second.Expired() || it->second.UseCount() == 0)
            {
                unused.push_back(it->first);
                it = m_LoadedAssets.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    for (const auto& uuid : unused)
        NotifySubscribers(uuid, AssetEventType::Unloaded);
}

IAssetLoader* AssetManager::FindLoader(const std::string& ext) const
{
    std::shared_lock<std::shared_mutex> lock(m_AssetMutex);
    for (const auto& loader : m_Loaders)
        for (const auto& supported : loader->GetSupportedExtensions())
            if (supported == ext)
                return loader.get();
    return nullptr;
}
