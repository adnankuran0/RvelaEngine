#include "rvelapch.h"
#include "AssetRegistry.h"
#include "Core/VFS.h"
#include <nlohmann/json.hpp>
using json = nlohmann::json;
#include "Asset/CacheTypes/TextureCacheHeader.h"
#include "Core/Log.h"
#include "Utils/ProjectManager.h"
#include <fstream>
#include <algorithm>
#include <cctype>

using namespace rv;

void AssetRegistry::Clear()
{
    m_AssetDir.clear();
    m_UUIDToPath.clear();
    m_PathToUUID.clear();
    m_Metas.clear();
}

void AssetRegistry::Scan(const std::filesystem::path& assetDir)
{
    std::filesystem::path targetDir = assetDir;
    if (targetDir.empty())
        targetDir = m_AssetDir;
    if (targetDir.empty() && ProjectManager::IsProjectLoaded())
        targetDir = ProjectManager::GetAssetDirectory();

    Clear();
    m_AssetDir = targetDir;

    std::error_code ec;
    if (m_AssetDir.empty() || !std::filesystem::exists(m_AssetDir, ec) || !std::filesystem::is_directory(m_AssetDir, ec))
    {
        LOG_WARN("[AssetRegistry::Scan] Directory does not exist or is not a directory: {}", m_AssetDir.string());
        return;
    }

    auto cacheRoot = m_AssetDir / ".cache";

    static const std::unordered_set<std::string> s_TrackOnlyExtensions = {
        ".rscene", ".lua", ".mp3", ".wav", ".rshader", ".rmat", ".ranimlib", ".rprefab", ".rterrain"
    };

    for (auto& entry : std::filesystem::recursive_directory_iterator(m_AssetDir, std::filesystem::directory_options::skip_permission_denied, ec))
    {
        if (ec)
        {
            LOG_ERROR("[AssetRegistry::Scan] Directory iteration error: {}", ec.message());
            break;
        }
        if (!entry.is_regular_file()) continue;
        auto path = entry.path().lexically_normal();

        if (path.extension() == ".rmeta") continue;
        if (path.string().find((m_AssetDir / ".cache").string()) != std::string::npos)
            continue;

        auto metaPath = AssetMeta::GetMetaPath(path);

        if (!std::filesystem::exists(metaPath))
        {
            if (s_TrackOnlyExtensions.count(path.extension().string()))
            {
                AssetMeta meta;
                meta.uuid = AssetUUID{};
                meta.importerID = (path.extension() == ".rprefab") ? "PrefabImporter" : "";
                std::error_code lwtEc;
                auto lastWrite = std::filesystem::last_write_time(path, lwtEc);
                if (!lwtEc)
                {
                    meta.lastWriteTime = std::chrono::duration_cast<std::chrono::seconds>(
                        lastWrite.time_since_epoch()).count();
                }
                meta.SaveToFile(metaPath);

                m_UUIDToPath[meta.uuid] = path;
                m_PathToUUID[path.string()] = meta.uuid;
                m_PathToUUID[path.generic_string()] = meta.uuid;
                m_Metas[meta.uuid] = meta;
            }
            continue;
        }

        AssetMeta meta;
        if (!meta.LoadFromFile(metaPath))
        {
            LOG_WARN("Meta load failed: {}", metaPath.filename().string());
            continue;
        }
        if (!meta.uuid.IsValid())
        {
            LOG_WARN("Invalid UUID: {}", metaPath.filename().string());
            continue;
        }

       
        if (meta.lastWriteTime == 0)
        {
            std::error_code lwtEc;
            auto lastWrite = std::filesystem::last_write_time(path, lwtEc);
            if (!lwtEc)
            {
                meta.lastWriteTime = std::chrono::duration_cast<std::chrono::seconds>(
                    lastWrite.time_since_epoch()).count();
                meta.SaveToFile(metaPath);
            }
        }

        if (m_UUIDToPath.contains(meta.uuid))
        {
            auto existingPath = m_UUIDToPath[meta.uuid];
            if (existingPath != path)
            {
                bool isTrueDuplicate = true;
                auto it = m_PathToUUID.find(existingPath.string());
                if (it == m_PathToUUID.end())
                    it = m_PathToUUID.find(existingPath.generic_string());
                if (it != m_PathToUUID.end() && it->second != meta.uuid)
                {
                    isTrueDuplicate = false;
                }

                if (isTrueDuplicate)
                {
                    LOG_WARN("[AssetRegistry::Scan] Duplicate UUID {} detected for '{}' and '{}'!",
                        meta.uuid.ToString(), existingPath.string(), path.string());
                    if (path.extension() == ".rprefab" && existingPath.extension() != ".rprefab")
                    {
                        meta.uuid = AssetUUID{};
                        meta.SaveToFile(metaPath);
                    }
                }
            }
        }

        m_UUIDToPath[meta.uuid] = path;
        m_PathToUUID[path.string()] = meta.uuid;
        m_PathToUUID[path.generic_string()] = meta.uuid;
        m_Metas[meta.uuid] = meta;

        for (auto& sub : meta.subAssets)
        {
            if (!sub.uuid.IsValid()) continue;

            if (sub.hasCache)
            {
                std::string subExt = sub.type == "Mesh" ? ".rmesh"
                    : sub.type == "SkeletalMesh" ? ".rskmesh"
                    : sub.type == "Texture" ? ".rtex"
                    : "";
                auto cachePath = GetCacheDir() / (sub.uuid.ToString() + subExt);
                m_UUIDToPath[sub.uuid] = cachePath;
                m_PathToUUID[cachePath.string()] = sub.uuid;
                m_PathToUUID[cachePath.generic_string()] = sub.uuid;
            }
            else if (sub.type == "Material")
            {
                auto candidate = path.parent_path() / (path.stem().string() + "_" + sub.name + ".rmat");
                if (!std::filesystem::exists(candidate))
                    candidate = path.parent_path() / (path.stem().string() + "_Mat" + std::to_string(sub.index) + ".rmat");
                if (!std::filesystem::exists(candidate))
                    candidate = path.parent_path() / (sub.name + ".rmat");

                if (std::filesystem::exists(candidate))
                {
                    m_UUIDToPath[sub.uuid] = candidate;
                    m_PathToUUID[candidate.string()] = sub.uuid;
                    m_PathToUUID[candidate.generic_string()] = sub.uuid;

                    auto matMetaPath = AssetMeta::GetMetaPath(candidate);
                    if (std::filesystem::exists(matMetaPath))
                    {
                        AssetMeta matMeta;
                        if (matMeta.LoadFromFile(matMetaPath))
                            m_Metas[sub.uuid] = matMeta;
                    }
                }
            }
            else if (!m_UUIDToPath.contains(sub.uuid))
            {
                m_UUIDToPath[sub.uuid] = path;
            }

            if (!m_Metas.contains(sub.uuid))
            {
                AssetMeta subMeta;
                subMeta.uuid = sub.uuid;
                subMeta.importerID = sub.type == "Mesh" ? "MeshImporter"
                    : sub.type == "SkeletalMesh" ? "SkeletalMeshImporter"
                    : sub.type == "Material" ? "MaterialLoader"
                    : "";
                m_Metas[sub.uuid] = subMeta;
            }
        }
    }

    if (std::filesystem::exists(cacheRoot))
    {
        for (auto& entry : std::filesystem::directory_iterator(cacheRoot))
        {
            if (!entry.is_regular_file()) continue;
            auto cachePath = entry.path();
            auto ext = cachePath.extension().string();

            if (ext != ".rmesh" && ext != ".rskmesh" && ext != ".rtex" && ext != ".rprefab" && ext != ".rmat" )
                continue;

            auto uuid = AssetUUID::FromString(cachePath.stem().string());
            if (!uuid.IsValid())
            {
                LOG_WARN("Invalid UUID in filename");
                continue;
            }

            bool hasMeta = m_Metas.contains(uuid);
            bool hasPath = m_UUIDToPath.contains(uuid);

            if (ext == ".rtex" && hasPath)
            {
                auto sourcePath = m_UUIDToPath[uuid];
                std::string sourceExtension = sourcePath.extension().string();
                std::transform(sourceExtension.begin(), sourceExtension.end(), sourceExtension.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (sourceExtension == ".hdr")
                {
                    TextureCacheHeader header{};
                    std::ifstream cacheFile(cachePath, std::ios::binary);
                    cacheFile.read(reinterpret_cast<char*>(&header), sizeof(header));
                    const uint64_t channels = header.format == TextureFormat::RGB32F ? 3u
                        : header.format == TextureFormat::RGBA32F ? 4u : 0u;
                    const uint64_t expectedSize = static_cast<uint64_t>(header.width) * header.height * channels * sizeof(float);
                    const bool validHDRCache = cacheFile && header.magic == MAGIC_TEXTURE &&
                        header.version == TEXTURE_CACHE_VERSION && channels != 0 && !header.isSRGB &&
                        header.mipCount == 1 && header.dataSize == expectedSize;
                    if (!validHDRCache)
                    {
                        LOG_WARN("Ignoring outdated or invalid HDR texture cache: {}", cachePath.string());
                        continue;
                    }
                }
            }

            if (!hasMeta)
            {
                std::error_code ec;
                std::filesystem::remove(cachePath, ec);

                if (ec)
                    LOG_ERROR("Failed to delete cache: {}", cachePath.string());

                continue;
            }

            bool alreadyHasCachePath = hasPath &&
                m_UUIDToPath[uuid].string().find(".cache") != std::string::npos;

            if (!alreadyHasCachePath)
            {
                m_UUIDToPath[uuid] = cachePath;
                m_PathToUUID[cachePath.string()] = uuid;
            }
        }
    }
    else
    {
        LOG_WARN(".cache does not exist: {}", cacheRoot.string());
    }
}

void AssetRegistry::RegisterSubAsset(const AssetUUID& uuid,
    const std::filesystem::path& cachePath,
    const std::string& importerID)
{
    m_UUIDToPath[uuid] = cachePath;
    m_PathToUUID[cachePath.string()] = uuid;

    auto it = m_Metas.find(uuid);
    if (it == m_Metas.end())
    {
        AssetMeta meta;
        meta.uuid = uuid;
        meta.importerID = importerID;
        m_Metas[uuid] = meta;
    }
    else
    {
        if (it.value().importerID.empty())
            it.value().importerID = importerID;
    }
}

AssetMeta AssetRegistry::GetMeta(const AssetUUID& uuid) const
{
    auto it = m_Metas.find(uuid);
    if (it == m_Metas.end())
    {
        LOG_WARN("Meta not found for UUID: {}", uuid.ToString());
        return {};
    }
    return it->second;
}

AssetMeta AssetRegistry::GetOrCreateMeta(const std::filesystem::path& path)
{
    auto normalPath = path.lexically_normal();
    auto pathIt = m_PathToUUID.find(normalPath.string());
    if (pathIt == m_PathToUUID.end())
        pathIt = m_PathToUUID.find(normalPath.generic_string());

    if (pathIt != m_PathToUUID.end())
    {
        auto metaIt = m_Metas.find(pathIt->second);
        if (metaIt != m_Metas.end())
            return metaIt->second;
    }

    auto metaPath = AssetMeta::GetMetaPath(normalPath);
    if (std::filesystem::exists(metaPath))
    {
        AssetMeta meta;
        if (meta.LoadFromFile(metaPath))
        {
            if (meta.lastWriteTime == 0)
            {
                std::error_code ec;
                auto lastWrite = std::filesystem::last_write_time(normalPath, ec);
                if (!ec)
                {
                    meta.lastWriteTime = std::chrono::duration_cast<std::chrono::seconds>(
                        lastWrite.time_since_epoch()).count();
                    meta.SaveToFile(metaPath);
                }
            }

            m_UUIDToPath[meta.uuid] = normalPath;
            m_PathToUUID[normalPath.string()] = meta.uuid;
            m_PathToUUID[normalPath.generic_string()] = meta.uuid;
            m_Metas[meta.uuid] = meta;
            for (auto& sub : meta.subAssets)
            {
                if (!sub.uuid.IsValid()) continue;

                if (sub.hasCache)
                {
                    std::string subExt = sub.type == "Mesh" ? ".rmesh"
                        : sub.type == "SkeletalMesh" ? ".rskmesh"
                        : sub.type == "Texture" ? ".rtex"
                        : "";
                    auto cachePath = GetCacheDir() / (sub.uuid.ToString() + subExt);
                    m_UUIDToPath[sub.uuid] = cachePath;
                    m_PathToUUID[cachePath.string()] = sub.uuid;
                    m_PathToUUID[cachePath.generic_string()] = sub.uuid;
                }
                else if (sub.type == "Material")
                {
                    auto candidate = normalPath.parent_path() / (normalPath.stem().string() + "_" + sub.name + ".rmat");
                    if (!std::filesystem::exists(candidate))
                        candidate = normalPath.parent_path() / (normalPath.stem().string() + "_Mat" + std::to_string(sub.index) + ".rmat");
                    if (!std::filesystem::exists(candidate))
                        candidate = normalPath.parent_path() / (sub.name + ".rmat");

                    if (std::filesystem::exists(candidate))
                    {
                        m_UUIDToPath[sub.uuid] = candidate;
                        m_PathToUUID[candidate.string()] = sub.uuid;
                        m_PathToUUID[candidate.generic_string()] = sub.uuid;
                    }
                }
                else if (!m_UUIDToPath.contains(sub.uuid))
                {
                    m_UUIDToPath[sub.uuid] = normalPath;
                }
            }
            return meta;
        }
    }

    AssetMeta meta;
    meta.uuid = AssetUUID{};
    meta.importerID = "";
    meta.lastWriteTime = 0;

    meta.SaveToFile(metaPath);

    m_UUIDToPath[meta.uuid] = normalPath;
    m_PathToUUID[normalPath.string()] = meta.uuid;
    m_PathToUUID[normalPath.generic_string()] = meta.uuid;
    m_Metas[meta.uuid] = meta;

    return meta;
}

void AssetRegistry::SaveMeta(const std::filesystem::path& path, const AssetMeta& meta)
{
    auto normalPath = path.lexically_normal();
    auto metaPath = AssetMeta::GetMetaPath(normalPath);
    meta.SaveToFile(metaPath);

    m_Metas[meta.uuid] = meta;
    m_UUIDToPath[meta.uuid] = normalPath;
    m_PathToUUID[normalPath.string()] = meta.uuid;
    m_PathToUUID[normalPath.generic_string()] = meta.uuid;

    for (auto& sub : meta.subAssets)
    {
        if (!sub.uuid.IsValid()) continue;

        if (sub.hasCache)
        {
            std::string subExt = sub.type == "Mesh" ? ".rmesh"
                : sub.type == "SkeletalMesh" ? ".rskmesh"
                : sub.type == "Texture" ? ".rtex"
                : "";
            auto cachePath = GetCacheDir() / (sub.uuid.ToString() + subExt);
            m_UUIDToPath[sub.uuid] = cachePath;
            m_PathToUUID[cachePath.string()] = sub.uuid;
            m_PathToUUID[cachePath.generic_string()] = sub.uuid;
        }
        else if (sub.type == "Material")
        {
            auto candidate = normalPath.parent_path() / (normalPath.stem().string() + "_" + sub.name + ".rmat");
            if (!std::filesystem::exists(candidate))
                candidate = normalPath.parent_path() / (normalPath.stem().string() + "_Mat" + std::to_string(sub.index) + ".rmat");
            if (!std::filesystem::exists(candidate))
                candidate = normalPath.parent_path() / (sub.name + ".rmat");

            if (std::filesystem::exists(candidate))
            {
                m_UUIDToPath[sub.uuid] = candidate;
                m_PathToUUID[candidate.string()] = sub.uuid;
                m_PathToUUID[candidate.generic_string()] = sub.uuid;
            }
        }
        else if (!m_UUIDToPath.contains(sub.uuid))
        {
            m_UUIDToPath[sub.uuid] = normalPath;
        }

        if (!m_Metas.contains(sub.uuid))
        {
            AssetMeta subMeta;
            subMeta.uuid = sub.uuid;
            subMeta.importerID = sub.type == "Mesh" ? "MeshImporter"
                : sub.type == "SkeletalMesh" ? "SkeletalMeshImporter"
                : sub.type == "Material" ? "MaterialLoader"
                : "";
            m_Metas[sub.uuid] = subMeta;
        }
    }
}

bool AssetRegistry::Exists(const AssetUUID& uuid) const
{
    return m_UUIDToPath.contains(uuid);
}

std::filesystem::path AssetRegistry::GetPath(const AssetUUID& uuid) const
{
    auto it = m_UUIDToPath.find(uuid);
    if (it == m_UUIDToPath.end())
    {
        LOG_WARN("Path not found for UUID: {}", uuid.ToString());
        return {};
    }
    return it->second;
}

AssetUUID AssetRegistry::GetUUID(const std::filesystem::path& path) const
{
    auto normalPath = path.lexically_normal();
    std::string pathStr = normalPath.string();

    auto it = m_PathToUUID.find(pathStr);
    if (it != m_PathToUUID.end())
        return it->second;

    std::string genericStr = normalPath.generic_string();
    it = m_PathToUUID.find(genericStr);
    if (it != m_PathToUUID.end())
        return it->second;

    std::string relativeToAssets = genericStr;
    if (relativeToAssets.starts_with("Assets/"))
        relativeToAssets = relativeToAssets.substr(7);

    if (!m_AssetDir.empty())
    {
        auto combined = (m_AssetDir / relativeToAssets).lexically_normal();
        it = m_PathToUUID.find(combined.string());
        if (it != m_PathToUUID.end())
            return it->second;
    }

    for (const auto& [uuid, fullPath] : m_UUIDToPath)
    {
        std::string fullGeneric = fullPath.generic_string();
        if (fullGeneric.ends_with(genericStr) ||
            fullGeneric.ends_with(relativeToAssets) ||
            fullPath.filename().generic_string() == genericStr)
        {
            return uuid;
        }
    }

    if (pathStr.length() == 36 && pathStr[8] == '-' && pathStr[13] == '-' && pathStr[18] == '-' && pathStr[23] == '-')
    {
        AssetUUID parsed = AssetUUID::FromString(pathStr);
        if (parsed.IsValid())
            return parsed;
    }

    return AssetUUID::Invalid();
}

std::vector<AssetUUID> AssetRegistry::GetDependencies(const AssetUUID& uuid) const
{
    auto it = m_Metas.find(uuid);
    if (it == m_Metas.end())
        return {};
    return it->second.dependencies;
}

AssetUUID AssetRegistry::FindPrefabByName(const std::string& name) const
{
    if (name.empty()) return AssetUUID::Invalid();

    std::string cleanName = name;
    auto clonePos = cleanName.find("(Clone)");
    if (clonePos != std::string::npos)
        cleanName = cleanName.substr(0, clonePos);

    while (!cleanName.empty() && (std::isdigit(cleanName.back()) || cleanName.back() == ' '))
        cleanName.pop_back();

    if (cleanName.empty())
        cleanName = name;

    for (const auto& [uuid, path] : m_UUIDToPath)
    {
        if (path.extension() == ".rprefab")
        {
            std::string stem = path.stem().string();
            if (stem == cleanName || stem == name)
                return uuid;
        }
    }

    for (const auto& [uuid, path] : m_UUIDToPath)
    {
        if (path.extension() == ".rprefab")
        {
            std::string stem = path.stem().string();
            if (_stricmp(stem.c_str(), cleanName.c_str()) == 0 || _stricmp(stem.c_str(), name.c_str()) == 0)
                return uuid;
        }
    }

    for (const auto& [uuid, path] : m_UUIDToPath)
    {
        if (path.extension() == ".rprefab")
        {
            std::string stem = path.stem().string();
            if (cleanName.starts_with(stem) || stem.starts_with(cleanName))
                return uuid;
        }
    }

    return AssetUUID::Invalid();
}

AssetUUID AssetRegistry::FindPrefabByDependency(const AssetUUID& subAssetUUID) const
{
    if (!subAssetUUID.IsValid()) return AssetUUID::Invalid();

    for (const auto& [uuid, meta] : m_Metas)
    {
        auto it = m_UUIDToPath.find(uuid);
        if (it != m_UUIDToPath.end() && it->second.extension() == ".rprefab")
        {
            for (const auto& dep : meta.dependencies)
            {
                if (dep == subAssetUUID)
                    return uuid;
            }
        }
    }

    auto pathIt = m_UUIDToPath.find(subAssetUUID);
    if (pathIt != m_UUIDToPath.end())
    {
        auto p = pathIt->second;
        p.replace_extension(".rprefab");
        auto prefUUID = GetUUID(p);
        if (prefUUID.IsValid())
            return prefUUID;
    }

    return AssetUUID::Invalid();
}

void AssetRegistry::RegisterPath(const AssetUUID& uuid, const std::filesystem::path& path)
{
    auto normalPath = path.lexically_normal();
    m_UUIDToPath[uuid] = normalPath;
    m_PathToUUID[normalPath.string()] = uuid;
    m_PathToUUID[normalPath.generic_string()] = uuid;
}


bool AssetRegistry::ScanFromVFS()
{
    if (!VFS::Get().IsMounted())
        return false;

    std::string manifestJsonStr;
    if (!VFS::Get().ReadTextFile("manifest.json", manifestJsonStr))
    {
        LOG_WARN("[AssetRegistry::ScanFromVFS] manifest.json not found in VFS");
        return false;
    }

    Clear();
    m_AssetDir = "Assets";

    try
    {
        json manifest = json::parse(manifestJsonStr);
        if (!manifest.is_array())
        {
            LOG_ERROR("[AssetRegistry::ScanFromVFS] manifest.json root is not an array");
            return false;
        }

        for (const auto& item : manifest)
        {
            if (!item.contains("uuid") || !item.contains("path") || !item.contains("meta"))
                continue;

            AssetUUID uuid = AssetUUID::FromString(item["uuid"].get<std::string>());
            if (!uuid.IsValid()) continue;

            std::filesystem::path path = item["path"].get<std::string>();
            AssetMeta meta;
            meta.LoadFromJson(item["meta"]);

            m_UUIDToPath[uuid] = path;
            m_PathToUUID[path.string()] = uuid;
            m_PathToUUID[path.generic_string()] = uuid;
            m_Metas[uuid] = meta;

            auto rtexCache = GetCacheDir() / (uuid.ToString() + ".rtex");
            if (meta.importerID == "TextureImporter" || VFS::Get().FileExists(rtexCache.generic_string()))
            {
                m_UUIDToPath[uuid] = rtexCache;
                m_PathToUUID[rtexCache.string()] = uuid;
                m_PathToUUID[rtexCache.generic_string()] = uuid;
            }

            auto rmeshCache = GetCacheDir() / (uuid.ToString() + ".rmesh");
            if (VFS::Get().FileExists(rmeshCache.generic_string()))
            {
                m_UUIDToPath[uuid] = rmeshCache;
                m_PathToUUID[rmeshCache.string()] = uuid;
                m_PathToUUID[rmeshCache.generic_string()] = uuid;
            }

            auto rskmeshCache = GetCacheDir() / (uuid.ToString() + ".rskmesh");
            if (VFS::Get().FileExists(rskmeshCache.generic_string()))
            {
                m_UUIDToPath[uuid] = rskmeshCache;
                m_PathToUUID[rskmeshCache.string()] = uuid;
                m_PathToUUID[rskmeshCache.generic_string()] = uuid;
            }

            for (auto& sub : meta.subAssets)
            {
                if (!sub.uuid.IsValid()) continue;

                if (sub.hasCache)
                {
                    std::string subExt = sub.type == "Mesh" ? ".rmesh"
                        : sub.type == "SkeletalMesh" ? ".rskmesh"
                        : sub.type == "Texture" ? ".rtex"
                        : "";
                    auto cachePath = GetCacheDir() / (sub.uuid.ToString() + subExt);
                    m_UUIDToPath[sub.uuid] = cachePath;
                    m_PathToUUID[cachePath.string()] = sub.uuid;
                    m_PathToUUID[cachePath.generic_string()] = sub.uuid;
                }
                else if (sub.type == "Material")
                {
                    auto candidate = path.parent_path() / (path.stem().string() + "_" + sub.name + ".rmat");
                    if (m_PathToUUID.contains(candidate.string()) || m_PathToUUID.contains(candidate.generic_string()))
                    {
                        m_UUIDToPath[sub.uuid] = candidate;
                    }
                    else if (!m_UUIDToPath.contains(sub.uuid))
                    {
                        m_UUIDToPath[sub.uuid] = candidate;
                    }
                }
                else if (!m_UUIDToPath.contains(sub.uuid))
                {
                    m_UUIDToPath[sub.uuid] = path;
                }

                if (!m_Metas.contains(sub.uuid))
                {
                    AssetMeta subMeta;
                    subMeta.uuid = sub.uuid;
                    subMeta.importerID = sub.type == "Mesh" ? "MeshImporter"
                        : sub.type == "SkeletalMesh" ? "SkeletalMeshImporter"
                        : sub.type == "Material" ? "MaterialLoader"
                        : "";
                    m_Metas[sub.uuid] = subMeta;
                }
            }
        }

        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("[AssetRegistry::ScanFromVFS] Error parsing manifest.json: {}", e.what());
        return false;
    }
}
