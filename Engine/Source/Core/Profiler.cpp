#include "rvelapch.h"
#include "Profiler.h"
#include <glad/gl.h>
#include <algorithm>
#include <numeric>

namespace rv {

namespace {
    constexpr GLenum GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NV = 0x9048;
    constexpr GLenum GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NV = 0x9049;
}

Profiler::Profiler()
    : m_CPUHistory(HISTORY_SIZE, 0.0f)
    , m_GPUHistory(HISTORY_SIZE, 0.0f)
    , m_FPSHistory(HISTORY_SIZE, 0.0f)
{
}

Profiler::~Profiler()
{
    for (auto& frame : m_GPUFrames)
        for (auto& interval : frame.intervals)
            glDeleteQueries(2, interval.queries);
}

void Profiler::BeginFrame()
{
    m_FrameStartTime = std::chrono::high_resolution_clock::now();
    m_CPUScopeStack.clear();
    m_CurrentCPUSamples.clear();

    m_CurrentBuffer = (m_CurrentBuffer + 1) % QUERY_BUFFER_COUNT;
    auto& frame = m_GPUFrames[m_CurrentBuffer];
    const size_t count = frame.used;
    frame.used = 0;
    m_GPUStack.clear();
    if (!count || m_IsPaused) return;

    // The final top-level scope ends last. Drop a late frame instead of blocking.
    size_t last = count - 1;
    last = frame.intervals[last].root;
    GLint ready = 0;
    glGetQueryObjectiv(frame.intervals[last].queries[1], GL_QUERY_RESULT_AVAILABLE, &ready);
    if (!ready) return;

    m_DisplayedGPUSamples.clear();
    m_RenderStats = frame.stats;
    m_GPUFrameTimeMs = 0.0f;
    for (size_t i = 0; i < count; ++i)
    {
        const auto& interval = frame.intervals[i];
        GLuint64 start = 0, end = 0;
        glGetQueryObjectui64v(interval.queries[0], GL_QUERY_RESULT, &start);
        glGetQueryObjectui64v(interval.queries[1], GL_QUERY_RESULT, &end);
        if (end < start) continue;
        const float ms = static_cast<float>(end - start) * 1e-6f;
        const bool child = interval.root != i;
        if (!child) m_GPUFrameTimeMs += ms;
        const auto& rootName = frame.intervals[interval.root].name;

        // Multiple terrains or views can submit the same scope more than once.
        auto it = std::find_if(m_DisplayedGPUSamples.begin(), m_DisplayedGPUSamples.end(),
            [&](const GPUSample& s) {
                return s.name == interval.name && (child ? s.parent == rootName : s.parent.empty());
            });
        if (it == m_DisplayedGPUSamples.end())
        {
            auto& sample = m_DisplayedGPUSamples.emplace_back();
            sample.name = interval.name;
            if (child) sample.parent = rootName;
            sample.durationMs = ms;
        }
        else
            it->durationMs += ms;
    }
    for (auto& sample : m_DisplayedGPUSamples)
    {
        auto& agg = m_GPUAggregates[sample.name];
        sample.callCount = ++agg.callCount;
        agg.avgMs += (sample.durationMs - agg.avgMs) / std::min(agg.callCount, 60u);
        sample.avgMs = agg.avgMs;
        sample.minMs = agg.minMs = std::min(agg.minMs, sample.durationMs);
        sample.maxMs = agg.maxMs = std::max(agg.maxMs, sample.durationMs);
    }
}

void Profiler::EndFrame()
{
    auto frameEndTime = std::chrono::high_resolution_clock::now();
    float cpuDuration = std::chrono::duration<float, std::milli>(frameEndTime - m_FrameStartTime).count();

    if (!m_IsPaused)
    {
        m_CPUFrameTimeMs = cpuDuration;
        m_FPS = (m_CPUFrameTimeMs > 0.001f) ? (1000.0f / m_CPUFrameTimeMs) : 0.0f;

        m_DisplayedCPUSamples = m_CurrentCPUSamples;

        // GPU samples are resolved together in BeginFrame.

        m_CPUHistory[m_HistoryOffset] = m_CPUFrameTimeMs;
        m_GPUHistory[m_HistoryOffset] = m_GPUFrameTimeMs;
        m_FPSHistory[m_HistoryOffset] = m_FPS;
        m_HistoryOffset = (m_HistoryOffset + 1) % HISTORY_SIZE;
    }

    m_FrameCounter++;
}

void Profiler::BeginCPUSample(const char* name)
{
    if (!name) return;

    InternalCPUScope scope;
    scope.name = name;
    scope.startTime = std::chrono::high_resolution_clock::now();
    scope.depth = static_cast<uint32_t>(m_CPUScopeStack.size());
    m_CPUScopeStack.push_back(scope);
}

void Profiler::EndCPUSample()
{
    if (m_CPUScopeStack.empty()) return;

    auto now = std::chrono::high_resolution_clock::now();
    InternalCPUScope scope = m_CPUScopeStack.back();
    m_CPUScopeStack.pop_back();

    float duration = std::chrono::duration<float, std::milli>(now - scope.startTime).count();

    auto& agg = m_CPUAggregates[scope.name];
    agg.callCount++;
    agg.avgMs += (duration - agg.avgMs) / std::min(agg.callCount, 60u);
    agg.minMs = std::min(agg.minMs, duration);
    agg.maxMs = std::max(agg.maxMs, duration);

    CPUSample sample;
    sample.name = scope.name;
    sample.durationMs = duration;
    sample.avgMs = agg.avgMs;
    sample.minMs = (agg.minMs == 999999.0f) ? 0.0f : agg.minMs;
    sample.maxMs = agg.maxMs;
    sample.callCount = agg.callCount;
    sample.depth = scope.depth;

    m_CurrentCPUSamples.push_back(sample);
}

void Profiler::BeginGPUSample(const char* name)
{
    auto& frame = m_GPUFrames[m_CurrentBuffer];
    if (frame.used == frame.intervals.size())
        glGenQueries(2, frame.intervals.emplace_back().queries);

    auto& interval = frame.intervals[frame.used];
    interval.root = m_GPUStack.empty() ? frame.used : m_GPUStack.front();
    interval.name = name ? name : "Unnamed";
    m_GPUStack.push_back(frame.used++);
    glQueryCounter(interval.queries[0], GL_TIMESTAMP);
}

void Profiler::EndGPUSample()
{
    if (m_GPUStack.empty()) return;
    auto& frame = m_GPUFrames[m_CurrentBuffer];
    glQueryCounter(frame.intervals[m_GPUStack.back()].queries[1], GL_TIMESTAMP);
    m_GPUStack.pop_back();
}

void Profiler::ResetStats()
{
    m_CPUAggregates.clear();
    m_GPUAggregates.clear();
    m_DisplayedGPUSamples.clear();
    m_GPUFrameTimeMs = 0.0f;
    for (auto& frame : m_GPUFrames)
        frame.used = 0;
    m_GPUStack.clear();

    std::fill(m_CPUHistory.begin(), m_CPUHistory.end(), 0.0f);
    std::fill(m_GPUHistory.begin(), m_GPUHistory.end(), 0.0f);
    std::fill(m_FPSHistory.begin(), m_FPSHistory.end(), 0.0f);
    m_HistoryOffset = 0;
}

Profiler::GPUMemoryInfo Profiler::GetGPUMemoryInfo() const
{
    GPUMemoryInfo info;

    GLint totalKb = 0;
    GLint availKb = 0;

    glGetIntegerv(GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NV, &totalKb);
    if (glGetError() == GL_NO_ERROR && totalKb > 0)
    {
        glGetIntegerv(GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NV, &availKb);
        info.isSupported = true;
        info.totalMemoryMB = totalKb / 1024;
        info.availableMemoryMB = availKb / 1024;
        return info;
    }

    info.isSupported = false;
    return info;
}

}
