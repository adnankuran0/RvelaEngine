#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace rv {

class VFS
{
public:
    static VFS& Get();

    bool Mount(const std::filesystem::path& pakPath);
    void Unmount();
    bool IsMounted() const noexcept;

    const std::filesystem::path& GetPakPath() const { return m_PakPath; }
    size_t GetFileCount() const;

    bool FileExists(const std::string& virtualPath) const;
    bool ReadFile(const std::string& virtualPath, std::vector<uint8_t>& outBuffer) const;
    bool ReadTextFile(const std::string& virtualPath, std::string& outText) const;
    std::vector<std::string> ListFiles(const std::string& directory = "") const;

    static std::string NormalizePath(const std::string& path);

private:
    VFS();
    ~VFS();
    VFS(const VFS&) = delete;
    VFS& operator=(const VFS&) = delete;

    void UnmountLocked();

    struct Impl;
    std::unique_ptr<Impl> m_Impl;

    mutable std::mutex m_Mutex;
    std::atomic<bool> m_IsMounted{ false };
    std::filesystem::path m_PakPath;
    std::unordered_map<std::string, uint32_t> m_PathToIndex;
    std::vector<std::string> m_OriginalFilePaths;
};

}
