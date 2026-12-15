#pragma once
#include "Renderer/FrameBuffer.h"
#include <cstdint>

namespace rv {

struct RenderFrame;
class Shader;

class TemporalAccumulator
{
public:
    static bool IsEnabled();

    void Reset();
    float GetNoiseOffset() const;
    void Resize(uint32_t width, uint32_t height);

    GLuint Execute(
        GLuint currentTex,
        uint32_t width,
        uint32_t height,
        FramebufferTextureFormat format,
        const RenderFrame& frame,
        float blendFactor = 0.88f,
        float depthThreshold = 0.06f,
        float clampGamma = 1.5f);

private:
    void RefreshUniforms();

    Framebuffer m_History[2];
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    FramebufferTextureFormat m_Format = FramebufferTextureFormat::RGBA16F;
    bool m_Initialized = false;
    bool m_HistoryValid = false;
    int m_WriteIndex = 0;
    uint32_t m_FrameIndex = 0;

    Shader* m_Shader = nullptr;
    GLuint m_ProgramID = 0;
    GLint m_TexelSize = -1;
    GLint m_HistoryValidLoc = -1;
    GLint m_BlendFactorLoc = -1;
    GLint m_DepthThresholdLoc = -1;
    GLint m_ClampGammaLoc = -1;
};

}
