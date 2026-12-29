#include "rvelapch.h"
#include "ShaderCache.h"
#include "Core/Log.h"
#include "Core/Path.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace rv {

namespace {

constexpr uint32_t kCacheMagic = 0x43535652u; // 'RVSC'
constexpr uint32_t kCacheVersion = 1u;
constexpr uint32_t kMaxBinarySize = 64u * 1024u * 1024u;

constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;

struct ShaderCacheHeader
{
    uint32_t magic;
    uint32_t version;
    uint32_t binaryFormat;
    uint32_t binarySize;
};

void Fnv1aUpdate(uint64_t& hash, const void* data, size_t size)
{
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i)
    {
        hash ^= bytes[i];
        hash *= kFnvPrime;
    }
}

std::string FormatHashHex(uint64_t hash)
{
    std::ostringstream oss;
    oss << std::hex << std::setfill('0') << std::setw(16) << hash;
    return oss.str();
}

std::string SafeGLString(GLenum name)
{
    const GLubyte* str = glGetString(name);
    return str ? reinterpret_cast<const char*>(str) : "";
}

} // namespace

ShaderCache& ShaderCache::Get()
{
    static ShaderCache s_Instance;
    return s_Instance;
}

void ShaderCache::Init()
{
    if (m_Initialized)
        return;

    if (glGetProgramBinary == nullptr || glProgramBinary == nullptr || glProgramParameteri == nullptr)
    {
        m_Supported = false;
        m_Initialized = true;
        return;
    }

    GLint numFormats = 0;
    glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &numFormats);
    if (numFormats <= 0)
    {
        m_Supported = false;
        m_Initialized = true;
        return;
    }

    std::string fingerprint = SafeGLString(GL_VENDOR) + "|" + SafeGLString(GL_RENDERER) + "|" + SafeGLString(GL_VERSION);
    uint64_t driverHash = kFnvOffsetBasis;
    Fnv1aUpdate(driverHash, fingerprint.data(), fingerprint.size());

    m_CacheDir = Path::GetExecutableDirectory() / "ShaderCache" / FormatHashHex(driverHash);

    std::error_code ec;
    std::filesystem::create_directories(m_CacheDir, ec);
    if (ec)
    {
        LOG_WARN("ShaderCache: Failed to create cache directory '{}': {}", m_CacheDir.string(), ec.message());
        m_CacheDir.clear();
        m_Supported = false;
        m_Initialized = true;
        return;
    }

    m_Hits = 0;
    m_Misses = 0;
    m_Supported = true;
    m_Initialized = true;
}

void ShaderCache::Shutdown()
{
    m_Initialized = false;
    m_Supported = false;
    m_CacheDir.clear();
    m_Hits = 0;
    m_Misses = 0;
}

uint64_t ShaderCache::HashPreprocessedSources(const std::vector<std::pair<GLenum, std::string>>& stages)
{
    std::vector<size_t> order(stages.size());
    for (size_t i = 0; i < stages.size(); ++i)
        order[i] = i;

    std::sort(order.begin(), order.end(), [&stages](size_t a, size_t b) {
        return stages[a].first < stages[b].first;
    });

    uint64_t hash = kFnvOffsetBasis;
    Fnv1aUpdate(hash, &kCacheVersion, sizeof(kCacheVersion));

    for (size_t idx : order)
    {
        const GLenum stageType = stages[idx].first;
        const std::string& src = stages[idx].second;
        const uint64_t len = static_cast<uint64_t>(src.size());

        Fnv1aUpdate(hash, &stageType, sizeof(stageType));
        Fnv1aUpdate(hash, &len, sizeof(len));
        if (!src.empty())
            Fnv1aUpdate(hash, src.data(), src.size());
    }

    return hash;
}

std::filesystem::path ShaderCache::GetEntryPath(uint64_t hash) const
{
    return m_CacheDir / (FormatHashHex(hash) + ".bin");
}

bool ShaderCache::TryLoadProgram(uint64_t hash, GLuint& outProgram)
{
    if (!IsEnabled())
        return false;

    const std::filesystem::path entryPath = GetEntryPath(hash);
    std::ifstream file(entryPath, std::ios::binary | std::ios::ate);
    if (!file.is_open())
    {
        ++m_Misses;
        return false;
    }

    const std::streamoff fileSize = file.tellg();
    if (fileSize < static_cast<std::streamoff>(sizeof(ShaderCacheHeader)))
    {
        file.close();
        std::error_code ec;
        std::filesystem::remove(entryPath, ec);
        ++m_Misses;
        return false;
    }

    file.seekg(0, std::ios::beg);
    ShaderCacheHeader header{};
    if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)))
    {
        file.close();
        std::error_code ec;
        std::filesystem::remove(entryPath, ec);
        ++m_Misses;
        return false;
    }

    const uint64_t payloadSize = static_cast<uint64_t>(fileSize) - sizeof(ShaderCacheHeader);
    if (header.magic != kCacheMagic ||
        header.version != kCacheVersion ||
        header.binarySize == 0 ||
        header.binarySize > kMaxBinarySize ||
        payloadSize != static_cast<uint64_t>(header.binarySize))
    {
        file.close();
        std::error_code ec;
        std::filesystem::remove(entryPath, ec);
        ++m_Misses;
        return false;
    }

    std::vector<uint8_t> data(header.binarySize);
    if (!file.read(reinterpret_cast<char*>(data.data()), header.binarySize))
    {
        file.close();
        std::error_code ec;
        std::filesystem::remove(entryPath, ec);
        ++m_Misses;
        return false;
    }
    file.close();

    GLuint program = glCreateProgram();
    if (program == 0)
    {
        ++m_Misses;
        return false;
    }

    glProgramBinary(program, static_cast<GLenum>(header.binaryFormat), data.data(), static_cast<GLsizei>(header.binarySize));

    GLint linkStatus = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linkStatus);
    if (linkStatus == GL_TRUE)
    {
        outProgram = program;
        ++m_Hits;
        return true;
    }

    while (glGetError() != GL_NO_ERROR) {}
    glDeleteProgram(program);
    std::error_code ec;
    std::filesystem::remove(entryPath, ec);
    ++m_Misses;
    return false;
}

bool ShaderCache::SaveProgram(uint64_t hash, GLuint program)
{
    if (!IsEnabled() || program == 0)
        return false;

    GLint length = 0;
    glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
    if (length <= 0 || static_cast<uint32_t>(length) > kMaxBinarySize)
        return false;

    std::vector<uint8_t> data(static_cast<size_t>(length));
    GLsizei written = 0;
    GLenum format = 0;
    glGetProgramBinary(program, length, &written, &format, data.data());
    if (written <= 0)
        return false;

    ShaderCacheHeader header{};
    header.magic = kCacheMagic;
    header.version = kCacheVersion;
    header.binaryFormat = static_cast<uint32_t>(format);
    header.binarySize = static_cast<uint32_t>(written);

    const std::filesystem::path finalPath = GetEntryPath(hash);
    std::filesystem::path tmpPath = finalPath;
    tmpPath += ".tmp";

    std::ofstream file(tmpPath, std::ios::binary | std::ios::trunc);
    if (!file.is_open())
        return false;

    file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    file.write(reinterpret_cast<const char*>(data.data()), written);
    file.flush();
    const bool writeOk = file.good();
    file.close();

    if (!writeOk)
    {
        std::error_code ec;
        std::filesystem::remove(tmpPath, ec);
        return false;
    }

    std::error_code ec;
    std::filesystem::rename(tmpPath, finalPath, ec);
    if (ec)
    {
        std::error_code removeEc;
        std::filesystem::remove(finalPath, removeEc);
        ec.clear();
        std::filesystem::rename(tmpPath, finalPath, ec);
        if (ec)
        {
            std::filesystem::remove(tmpPath, removeEc);
            return false;
        }
    }

    return true;
}

} // namespace rv
