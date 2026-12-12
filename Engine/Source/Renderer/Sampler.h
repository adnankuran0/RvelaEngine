#pragma once
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include "Core/GraphicsTypes.h"

namespace rv
{

class SamplerCache
{
public:
    static SamplerCache& Get()
    {
        static SamplerCache instance;
        return instance;
    }

    unsigned int GetOrCreate(const ResolvedSamplerDesc& desc);
    void Clear();

private:
    SamplerCache() = default;
    ~SamplerCache();

    struct Hash
    {
        size_t operator()(const ResolvedSamplerDesc& d) const
        {
            size_t h1 = std::hash<uint8_t>{}(static_cast<uint8_t>(d.minFilter));
            size_t h2 = std::hash<uint8_t>{}(static_cast<uint8_t>(d.magFilter));
            size_t h3 = std::hash<uint8_t>{}(static_cast<uint8_t>(d.wrap));
            size_t h4 = std::hash<uint32_t>{}(static_cast<uint32_t>(d.anisotropy * 100.0f));
            size_t h5 = std::hash<int32_t>{}(static_cast<int32_t>(std::lround(d.mipLodBias * 100.0f)));
            return h1 ^ (h2 << 1) ^ (h3 << 2) ^ (h4 << 3) ^ (h5 << 4);
        }
    };

    std::unordered_map<ResolvedSamplerDesc, unsigned int, Hash> m_Samplers;
};

class Sampler
{
public: 
    Sampler() = default;
    explicit Sampler(const SamplerDesc& desc);
    ~Sampler() = default;

    Sampler(const Sampler& other) = default;
    Sampler& operator=(const Sampler& other) = default;
    Sampler(Sampler&& other) noexcept = default;
    Sampler& operator=(Sampler&& other) noexcept = default;

    void Init(const SamplerDesc& desc);
    void Bind(unsigned int slot) const;
    void Unbind(unsigned int slot) const;
    unsigned int GetID() const;
    SamplerDesc& GetDesc() { return m_Desc; }
    const SamplerDesc& GetDesc() const { return m_Desc; }

private:
    SamplerDesc m_Desc;
};

}