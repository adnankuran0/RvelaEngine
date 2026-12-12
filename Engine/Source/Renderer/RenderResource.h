#pragma once
#include "GLAD/gl.h"
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace rv {

enum class RenderResourceType : uint8_t
{
    Texture = 0,
    Framebuffer
};

struct RenderResource
{
    RenderResourceType type = RenderResourceType::Texture;
    GLuint id = 0;
};

enum class RenderTargetID : uint16_t
{
    GBuffer = 0,
    AlbedoTexture,
    NormalTexture,
    DepthTexture,
    RoughnessTexture,
    MetallicTexture,
    EntityBuffer,
    EntityTexture,
    DirectionalShadowMap,
    PointShadowMap,
    SpotShadowMap,
    RawSSAOTexture,
    SSAOTexture,
    RawContactShadowTexture,
    ContactShadowTexture,
    ScreenBuffer,
    ScreenTexture,
    IntermediateBuffer,
    SkyboxTexture,
    SSGITexture,
    SSRTexture,
    MaterialMaskFBO,
    MaterialMaskColor,
    MaterialMaskInfo,
    VolumetricFogTexture,
    VelocityTexture,
    CurrLinearDepthTexture,
    PrevLinearDepthTexture,
    TAATexture,
    BrightTexture,
    BloomTexture,
    LensFlareTexture,
    MotionBlurTexture,
    CompositeTexture,
    FinalFramebuffer,
    FinalTexture,
    DebugBufferTexture,
    SelectedEntityMaskFBO,
    SelectedEntityMask,
    COUNT
};

class RenderTargetPool
{
public:
    void Register(RenderTargetID slot, RenderResource resource);

    const RenderResource* Get(RenderTargetID slot) const
    {
        const size_t idx = static_cast<size_t>(slot);
        if (idx < m_Slots.size() && m_Valid[idx])
            return &m_Slots[idx];
        return nullptr;
    }

    RenderResource* Get(RenderTargetID slot)
    {
        const size_t idx = static_cast<size_t>(slot);
        if (idx < m_Slots.size() && m_Valid[idx])
            return &m_Slots[idx];
        return nullptr;
    }

    GLuint GetID(RenderTargetID slot) const
    {
        const size_t idx = static_cast<size_t>(slot);
        if (idx < m_Slots.size() && m_Valid[idx])
            return m_Slots[idx].id;
        return 0;
    }

    // String-based overloads map known slots to O(1) RenderTargetID array entries
    void Register(const std::string& name, RenderResource resource);
    RenderResource* Get(const std::string& name);

    void Clear()
    {
        m_Valid.fill(false);
        m_Slots.fill(RenderResource{});
        m_CustomResources.clear();
    }

    static bool TryResolveSlot(const std::string& name, RenderTargetID& outSlot);
    static const char* GetSlotName(RenderTargetID slot);

private:
    std::array<RenderResource, static_cast<size_t>(RenderTargetID::COUNT)> m_Slots{};
    std::array<bool, static_cast<size_t>(RenderTargetID::COUNT)> m_Valid{};
    std::unordered_map<std::string, RenderResource> m_CustomResources;
};

using RenderResourceRegistry = RenderTargetPool;

}
