#include "rvelapch.h"
#include "VFS.h"
#include "Core/Log.h"
#include <miniz/miniz.h>
#include <algorithm>

namespace rv {

struct VFS::Impl
{
    mz_zip_archive archive{};
    bool archiveOpen = false;
};

VFS::VFS()
    : m_Impl(std::make_unique<Impl>())
{
}

VFS& VFS::Get()
{
    static VFS instance;
    return instance;
}

VFS::~VFS()
{
    Unmount();
}

std::string VFS::NormalizePath(const std::string& path)
{
    std::string norm = path;
    std::replace(norm.begin(), norm.end(), '\\', '/');

    while (!norm.empty() && (norm.front() == '/' || norm.front() == '.'))
    {
        if (norm.rfind("./", 0) == 0)
            norm = norm.substr(2);
        else if (norm.front() == '/')
            norm = norm.substr(1);
        else
            break;
    }

    std::transform(norm.begin(), norm.end(), norm.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    return norm;
}

bool VFS::Mount(const std::filesystem::path& pakPath)
{
    std::lock_guard<std::mutex> lock(m_Mutex);

    if (m_IsMounted.load(std::memory_order_acquire))
        UnmountLocked();

    std::error_code ec;
    if (!std::filesystem::exists(pakPath, ec) || !std::filesystem::is_regular_file(pakPath, ec))
    {
        LOG_WARN("[VFS] Cannot mount: '{}' does not exist or is not a file.", pakPath.string());
        return false;
    }

    memset(&m_Impl->archive, 0, sizeof(mz_zip_archive));

    if (!mz_zip_reader_init_file(&m_Impl->archive, pakPath.string().c_str(), 0))
    {
        mz_zip_error err = mz_zip_get_last_error(&m_Impl->archive);
        LOG_ERROR("[VFS] Failed to open zip archive '{}': error {}", pakPath.string(), static_cast<int>(err));
        return false;
    }

    m_Impl->archiveOpen = true;
    m_PakPath = pakPath;
    m_PathToIndex.clear();
    m_OriginalFilePaths.clear();

    const mz_uint fileCount = mz_zip_reader_get_num_files(&m_Impl->archive);
    m_OriginalFilePaths.reserve(fileCount);

    for (mz_uint i = 0; i < fileCount; ++i)
    {
        mz_zip_archive_file_stat stat;
        if (mz_zip_reader_file_stat(&m_Impl->archive, i, &stat))
        {
            if (stat.m_is_directory)
                continue;

            std::string originalPath = stat.m_filename;
            std::string normalized = NormalizePath(originalPath);
            m_PathToIndex[normalized] = i;
            m_OriginalFilePaths.push_back(std::move(originalPath));
        }
    }

    m_IsMounted.store(true, std::memory_order_release);
    return true;
}

void VFS::Unmount()
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    UnmountLocked();
}

void VFS::UnmountLocked()
{
    if (!m_IsMounted.load(std::memory_order_acquire) && !m_Impl->archiveOpen)
        return;

    if (m_Impl->archiveOpen)
    {
        mz_zip_reader_end(&m_Impl->archive);
        memset(&m_Impl->archive, 0, sizeof(mz_zip_archive));
        m_Impl->archiveOpen = false;
    }

    m_PathToIndex.clear();
    m_OriginalFilePaths.clear();
    m_PakPath.clear();
    m_IsMounted.store(false, std::memory_order_release);
}

bool VFS::IsMounted() const noexcept
{
    return m_IsMounted.load(std::memory_order_acquire);
}

size_t VFS::GetFileCount() const
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    return m_PathToIndex.size();
}

bool VFS::FileExists(const std::string& virtualPath) const
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (!m_IsMounted.load(std::memory_order_acquire))
        return false;

    std::string norm = NormalizePath(virtualPath);
    return m_PathToIndex.find(norm) != m_PathToIndex.end();
}

bool VFS::ReadFile(const std::string& virtualPath, std::vector<uint8_t>& outBuffer) const
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (!m_IsMounted.load(std::memory_order_acquire) || !m_Impl->archiveOpen)
        return false;

    std::string norm = NormalizePath(virtualPath);
    auto it = m_PathToIndex.find(norm);
    if (it == m_PathToIndex.end())
        return false;

    mz_zip_archive_file_stat stat;
    if (!mz_zip_reader_file_stat(&m_Impl->archive, it->second, &stat))
    {
        LOG_ERROR("[VFS] Failed to get file stat for '{}'", virtualPath);
        return false;
    }

    outBuffer.resize(static_cast<size_t>(stat.m_uncomp_size));
    if (stat.m_uncomp_size == 0)
        return true;

    if (!mz_zip_reader_extract_to_mem(&m_Impl->archive, it->second, outBuffer.data(), outBuffer.size(), 0))
    {
        LOG_ERROR("[VFS] Failed to extract file '{}'", virtualPath);
        outBuffer.clear();
        return false;
    }

    return true;
}

bool VFS::ReadTextFile(const std::string& virtualPath, std::string& outText) const
{
    std::vector<uint8_t> buffer;
    if (!ReadFile(virtualPath, buffer))
        return false;

    outText.assign(reinterpret_cast<const char*>(buffer.data()), buffer.size());
    return true;
}

std::vector<std::string> VFS::ListFiles(const std::string& directory) const
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    std::vector<std::string> results;

    std::string normDir = NormalizePath(directory);
    if (!normDir.empty() && normDir.back() != '/')
        normDir += '/';

    for (const auto& path : m_OriginalFilePaths)
    {
        std::string norm = NormalizePath(path);
        if (normDir.empty() || norm.rfind(normDir, 0) == 0)
        {
            results.push_back(path);
        }
    }

    return results;
}

}
