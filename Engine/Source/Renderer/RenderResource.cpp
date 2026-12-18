#include "rvelapch.h"
#include "RenderResource.h"
#include "GPUDebug.h"

namespace rv {

static constexpr std::array<const char*, static_cast<size_t>(RenderTargetID::COUNT)> s_SlotNames = {
    "GBuffer",
    "AlbedoTexture",
    "NormalTexture",
    "DepthTexture",
    "RoughnessTexture",
    "MetallicTexture",
    "SSSTexture",
    "EntityBuffer",
    "EntityTexture",
    "DirectionalShadowMap",
    "PointShadowMap",
    "SpotShadowMap",
    "RawSSAOTexture",
    "SSAOTexture",
    "RawContactShadowTexture",
    "ContactShadowTexture",
    "ScreenBuffer",
    "ScreenTexture",
    "IntermediateBuffer",
    "SkyboxTexture",
    "SSGITexture",
    "SSRTexture",
    "MaterialMaskFBO",
    "MaterialMaskColor",
    "MaterialMaskInfo",
    "VolumetricFogTexture",
    "VelocityTexture",
    "CurrLinearDepthTexture",
    "PrevLinearDepthTexture",
    "TAATexture",
    "DoFTexture",
    "BrightTexture",
    "BloomTexture",
    "LensFlareTexture",
    "MotionBlurTexture",
    "CompositeTexture",
    "FinalFramebuffer",
    "FinalTexture",
    "DebugBufferTexture",
    "SelectedEntityMaskFBO",
    "SelectedEntityMask"
};

const char* RenderTargetPool::GetSlotName(RenderTargetID slot)
{
    const size_t idx = static_cast<size_t>(slot);
    if (idx < s_SlotNames.size())
        return s_SlotNames[idx];
    return nullptr;
}

void RenderTargetPool::Register(RenderTargetID slot, RenderResource resource)
{
    const size_t idx = static_cast<size_t>(slot);
    if (idx < m_Slots.size())
    {
        const bool changed = !m_Valid[idx] || m_Slots[idx].id != resource.id || m_Slots[idx].type != resource.type;
        m_Slots[idx] = resource;
        m_Valid[idx] = (resource.id != 0);

        if (changed && resource.id != 0)
        {
            const GLenum target = (resource.type == RenderResourceType::Framebuffer) ? GL_FRAMEBUFFER : GL_TEXTURE;
            RV_GPU_OBJECT_LABEL(target, resource.id, s_SlotNames[idx]);
        }
    }
}

bool RenderTargetPool::TryResolveSlot(const std::string& name, RenderTargetID& outSlot)
{
    static const std::unordered_map<std::string, RenderTargetID> s_NameMap = {
        { "GBuffer", RenderTargetID::GBuffer },
        { "AlbedoTexture", RenderTargetID::AlbedoTexture },
        { "NormalTexture", RenderTargetID::NormalTexture },
        { "DepthTexture", RenderTargetID::DepthTexture },
        { "RoughnessTexture", RenderTargetID::RoughnessTexture },
        { "MetallicTexture", RenderTargetID::MetallicTexture },
        { "SSSTexture", RenderTargetID::SSSTexture },
        { "EntityBuffer", RenderTargetID::EntityBuffer },
        { "EntityTexture", RenderTargetID::EntityTexture },
        { "DirectionalShadowMap", RenderTargetID::DirectionalShadowMap },
        { "PointShadowMap", RenderTargetID::PointShadowMap },
        { "SpotShadowMap", RenderTargetID::SpotShadowMap },
        { "RawSSAOTexture", RenderTargetID::RawSSAOTexture },
        { "SSAOTexture", RenderTargetID::SSAOTexture },
        { "RawContactShadowTexture", RenderTargetID::RawContactShadowTexture },
        { "ContactShadowTexture", RenderTargetID::ContactShadowTexture },
        { "ScreenBuffer", RenderTargetID::ScreenBuffer },
        { "ScreenTexture", RenderTargetID::ScreenTexture },
        { "IntermediateBuffer", RenderTargetID::IntermediateBuffer },
        { "SkyboxTexture", RenderTargetID::SkyboxTexture },
        { "SSGITexture", RenderTargetID::SSGITexture },
        { "SSRTexture", RenderTargetID::SSRTexture },
        { "MaterialMaskFBO", RenderTargetID::MaterialMaskFBO },
        { "MaterialMaskColor", RenderTargetID::MaterialMaskColor },
        { "MaterialMaskInfo", RenderTargetID::MaterialMaskInfo },
        { "VolumetricFogTexture", RenderTargetID::VolumetricFogTexture },
        { "VelocityTexture", RenderTargetID::VelocityTexture },
        { "CurrLinearDepthTexture", RenderTargetID::CurrLinearDepthTexture },
        { "PrevLinearDepthTexture", RenderTargetID::PrevLinearDepthTexture },
        { "TAATexture", RenderTargetID::TAATexture },
        { "DoFTexture", RenderTargetID::DoFTexture },
        { "BrightTexture", RenderTargetID::BrightTexture },
        { "BloomTexture", RenderTargetID::BloomTexture },
        { "LensFlareTexture", RenderTargetID::LensFlareTexture },
        { "MotionBlurTexture", RenderTargetID::MotionBlurTexture },
        { "CompositeTexture", RenderTargetID::CompositeTexture },
        { "FinalFramebuffer", RenderTargetID::FinalFramebuffer },
        { "FinalTexture", RenderTargetID::FinalTexture },
        { "DebugBufferTexture", RenderTargetID::DebugBufferTexture },
        { "SelectedEntityMaskFBO", RenderTargetID::SelectedEntityMaskFBO },
        { "SelectedEntityMask", RenderTargetID::SelectedEntityMask }
    };

    auto it = s_NameMap.find(name);
    if (it != s_NameMap.end())
    {
        outSlot = it->second;
        return true;
    }
    return false;
}

void RenderTargetPool::Register(const std::string& name, RenderResource resource)
{
    RenderTargetID slot;
    if (TryResolveSlot(name, slot))
    {
        Register(slot, resource);
        return;
    }

    auto it = m_CustomResources.find(name);
    const bool changed = (it == m_CustomResources.end()) || it->second.id != resource.id || it->second.type != resource.type;
    m_CustomResources[name] = resource;

    if (changed && resource.id != 0)
    {
        const GLenum target = (resource.type == RenderResourceType::Framebuffer) ? GL_FRAMEBUFFER : GL_TEXTURE;
        RV_GPU_OBJECT_LABEL(target, resource.id, name.c_str());
    }
}

RenderResource* RenderTargetPool::Get(const std::string& name)
{
    RenderTargetID slot;
    if (TryResolveSlot(name, slot))
    {
        return Get(slot);
    }
    auto it = m_CustomResources.find(name);
    if (it != m_CustomResources.end())
        return &it->second;
    return nullptr;
}

}
