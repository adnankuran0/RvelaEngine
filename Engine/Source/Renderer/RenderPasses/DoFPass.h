#pragma once
#include "Renderer/RenderPass.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Framebuffer.h"

namespace rv {

class DoFPass : public RenderPass
{
public:
    const char* GetName() const override { return "DoFPass"; }
    ~DoFPass() override;

    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
    Framebuffer m_CoCFBO;
    Framebuffer m_DownsampleFBO;
    Framebuffer m_NearDilateH_FBO;
    Framebuffer m_NearDilateV_FBO;
    Framebuffer m_BokehFBO;
    Framebuffer m_CompositeFBO;

    GLuint m_AutoFocusSSBO = 0;
    bool m_AutoFocusReset = true;
};

}
