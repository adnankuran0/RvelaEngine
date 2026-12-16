#pragma once
#include "../RenderPass.h"
#include "Renderer/Framebuffer.h"
#include "Renderer/TemporalAccumulator.h"
#include <Renderer/RenderFrame.h>

namespace rv {

class SSGIPass : public RenderPass
{
public:
	const char* GetName() const override { return "SSGIPass"; }
    ~SSGIPass();
    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
    void EnsureRadiancePyramid(uint32_t width, uint32_t height);

    Framebuffer m_SSGIFBO;
    TemporalAccumulator m_Temporal;
    bool m_HalfResolution = true;

    GLuint m_RadiancePyramid = 0;
    GLuint m_PyramidFBO = 0;
    uint32_t m_PyramidWidth = 0;
    uint32_t m_PyramidHeight = 0;
    int m_PyramidMips = 1;
};

}
