#pragma once
#include "Renderer/RenderPass.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Framebuffer.h"

namespace rv {

class Shader;

class TAAPass : public RenderPass
{
public:
    const char* GetName() const override { return "TAAPass"; }
    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;
    bool RequiresUnjitteredCameraAfter() const noexcept override { return true; }

private:
    struct TAAUniforms
    {
        Shader* shader = nullptr;
        GLuint programID = 0;
        GLint texelSize = -1;
        GLint historyValid = -1;
        GLint sharpness = -1;
    };

    struct FogUniforms
    {
        Shader* shader = nullptr;
        GLuint programID = 0;
        GLint fogColor = -1;
        GLint fogDensity = -1;
        GLint fogStart = -1;
        GLint fogEnd = -1;
        GLint fogMode = -1;
    };

    void RefreshTAAUniforms();
    void RefreshFogUniforms();
    void EnsureTAAFramebuffers(uint32_t width, uint32_t height);

    Framebuffer m_HistoryFramebuffers[2];
    bool m_TAAInitialized = false;
    bool m_HistoryValid = false;
    int m_WriteIndex = 0;

    TAAUniforms m_TAAUniforms;
    FogUniforms m_FogUniforms;
};

}
