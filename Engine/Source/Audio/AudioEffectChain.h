#pragma once
#include "Audio/AudioEffects.h"
#include <cstring>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace rv {

class AudioEffectChain
{
public:
    void Add(std::shared_ptr<AudioEffect> effect)
    {
        if (!effect) return;
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Effects.push_back(std::move(effect));
    }

    void Remove(size_t index)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (index < m_Effects.size())
            m_Effects.erase(m_Effects.begin() + index);
    }

    void Move(size_t fromIndex, size_t toIndex)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (fromIndex >= m_Effects.size() || toIndex >= m_Effects.size() || fromIndex == toIndex)
            return;

        auto elem = std::move(m_Effects[fromIndex]);
        m_Effects.erase(m_Effects.begin() + fromIndex);
        m_Effects.insert(m_Effects.begin() + toIndex, std::move(elem));
    }

    void Clear()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Effects.clear();
    }

    void SetEffects(const std::vector<std::shared_ptr<AudioEffect>>& effects)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Effects = effects;
    }

    std::vector<std::shared_ptr<AudioEffect>>& GetEffects() { return m_Effects; }
    const std::vector<std::shared_ptr<AudioEffect>>& GetEffects() const { return m_Effects; }
    std::mutex& GetMutex() const { return m_Mutex; }

    void Process(const float* in, float* out, uint32_t frameCount, uint32_t channels, uint32_t sampleRate)
    {
        std::unique_lock<std::mutex> lock(m_Mutex, std::try_to_lock);
        if (!lock.owns_lock() || m_Effects.empty())
        {
            std::memcpy(out, in, static_cast<size_t>(frameCount) * channels * sizeof(float));
            return;
        }

        bool anyEnabled = false;
        for (const auto& fx : m_Effects)
        {
            if (fx && fx->enabled)
            {
                anyEnabled = true;
                break;
            }
        }

        if (!anyEnabled)
        {
            std::memcpy(out, in, static_cast<size_t>(frameCount) * channels * sizeof(float));
            return;
        }

        size_t sampleCount = static_cast<size_t>(frameCount) * channels;
        if (m_IntermediateBuffer.size() < sampleCount)
            m_IntermediateBuffer.resize(sampleCount);

        float* bufA = m_IntermediateBuffer.data();
        float* bufB = out;

        bool first = true;
        for (size_t i = 0; i < m_Effects.size(); ++i)
        {
            auto& fx = m_Effects[i];
            if (!fx || !fx->enabled) continue;

            const float* src = first ? in : bufA;
            float* dst = bufB;

            fx->Process(src, dst, frameCount, channels, sampleRate);

            first = false;
            std::swap(bufA, bufB);
        }

        if (bufA != out)
        {
            std::memcpy(out, m_IntermediateBuffer.data(), sampleCount * sizeof(float));
        }
    }

private:
    std::vector<std::shared_ptr<AudioEffect>> m_Effects;
    mutable std::mutex m_Mutex;
    std::vector<float> m_IntermediateBuffer;
};

}
