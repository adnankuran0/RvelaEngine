#pragma once
#include "../RenderPass.h"
#include "Renderer/FrameBuffer.h"

namespace rv {

class RenderPipeline;

class OverdrawPass : public RenderPass
{
public:
    const char* GetName() const override { return "OverdrawPass"; }
    explicit OverdrawPass(RenderPipeline* pipeline);
    ~OverdrawPass() override = default;

    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;

private:
    RenderPipeline* m_Pipeline = nullptr;
    Framebuffer m_Framebuffer;
};

}
