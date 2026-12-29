#pragma once

#include "GLAD/gl.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace rv {

class ShaderCache
{
public:
    static ShaderCache& Get();

    void Init();
    void Shutdown();

    bool IsEnabled() const noexcept { return m_Initialized && m_Supported; }
    const std::filesystem::path& GetCacheDirectory() const noexcept { return m_CacheDir; }
    uint32_t GetHitCount() const noexcept { return m_Hits; }
    uint32_t GetMissCount() const noexcept { return m_Misses; }

    static uint64_t HashPreprocessedSources(const std::vector<std::pair<GLenum, std::string>>& stages);

    bool TryLoadProgram(uint64_t hash, GLuint& outProgram);
    bool SaveProgram(uint64_t hash, GLuint program);

private:
    ShaderCache() = default;
    std::filesystem::path GetEntryPath(uint64_t hash) const;

    std::filesystem::path m_CacheDir;
    bool m_Initialized = false;
    bool m_Supported = false;
    uint32_t m_Hits = 0;
    uint32_t m_Misses = 0;
};

}
