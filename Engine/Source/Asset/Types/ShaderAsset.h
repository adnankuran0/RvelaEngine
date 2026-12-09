#pragma once
#include "Asset/Asset.h"
#include "Asset/AssetUUID.h"
#include "Core/GraphicsTypes.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace rv {

class ShaderAsset;

inline std::mutex& GetActiveShaderAssetsMutex()
{
    static std::mutex s_Mutex;
    return s_Mutex;
}

inline std::unordered_set<ShaderAsset*>& GetActiveShaderAssets()
{
    static std::unordered_set<ShaderAsset*> s_Active;
    return s_Active;
}

class ShaderAsset : public Asset
{
public:
    explicit ShaderAsset(AssetUUID uuid) : Asset(uuid)
    {
        std::lock_guard<std::mutex> lock(GetActiveShaderAssetsMutex());
        GetActiveShaderAssets().insert(this);
    }

    ~ShaderAsset() override
    {
        std::lock_guard<std::mutex> lock(GetActiveShaderAssetsMutex());
        GetActiveShaderAssets().erase(this);
    }

    std::filesystem::path filePath;
    std::filesystem::file_time_type lastWriteTime{};
    std::string source;

    // Parsed metadata populated by Renderer shader compiler
    bool isLit = true;
    ShaderRenderModes renderModes;
    std::vector<ShaderUniformDef> uniforms;
    std::string compileError;
    bool compileSuccess = false;

    uint64_t GetVersion() const noexcept { return m_Version.load(std::memory_order_acquire); }
    void BumpVersion() noexcept { m_Version.fetch_add(1, std::memory_order_release); }

    bool ReloadSource(const std::filesystem::path& path = {})
    {
        std::filesystem::path targetPath = path.empty() ? filePath : path;
        if (targetPath.empty())
            return false;

        std::ifstream file(targetPath);
        if (!file)
            return false;

        std::ostringstream ss;
        ss << file.rdbuf();
        source = ss.str();
        filePath = targetPath;
        std::error_code ec;
        lastWriteTime = std::filesystem::last_write_time(targetPath, ec);
        BumpVersion();
        return true;
    }

    bool IsValid() const noexcept { return !source.empty(); }

    const ShaderUniformDef* FindUniform(const std::string& name) const
    {
        for (const auto& u : uniforms)
        {
            if (u.name == name)
                return &u;
        }
        return nullptr;
    }

    static bool CheckHotReload()
    {
        using namespace std::chrono;
        static auto lastCheck = steady_clock::now();
        auto now = steady_clock::now();
        if (duration_cast<milliseconds>(now - lastCheck).count() < 500)
            return false;
        lastCheck = now;

        bool anyReloaded = false;
        std::lock_guard<std::mutex> lock(GetActiveShaderAssetsMutex());
        for (ShaderAsset* asset : GetActiveShaderAssets())
        {
            if (!asset || asset->filePath.empty())
                continue;

            std::error_code ec;
            if (!std::filesystem::exists(asset->filePath, ec))
                continue;

            auto currentWriteTime = std::filesystem::last_write_time(asset->filePath, ec);
            if (!ec)
            {
                if (asset->lastWriteTime == std::filesystem::file_time_type{})
                {
                    asset->lastWriteTime = currentWriteTime;
                }
                else if (currentWriteTime != asset->lastWriteTime)
                {
                    asset->lastWriteTime = currentWriteTime;
                    if (asset->ReloadSource())
                        anyReloaded = true;
                }
            }
        }
        return anyReloaded;
    }

private:
    friend class ShaderLoader;
    std::atomic<uint64_t> m_Version{ 1 };
};

}
