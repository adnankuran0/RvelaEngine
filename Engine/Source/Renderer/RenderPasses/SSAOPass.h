#pragma once
#include "../RenderPass.h"
#include "Renderer/Framebuffer.h"
#include "Renderer/TemporalAccumulator.h"
#include <Renderer/RenderFrame.h>

namespace rv {

class SSAOPass : public RenderPass
{
public:
    const char* GetName() const override { return "SSAOPass"; }
    ~SSAOPass() override = default;
    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
    Framebuffer m_RawFramebuffer;
    Framebuffer m_BlurFramebuffer;
    TemporalAccumulator m_Temporal;
    bool m_HalfResolution = true;
};

}
