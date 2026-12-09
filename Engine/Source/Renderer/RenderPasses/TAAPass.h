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

private:
    struct VelocityUniforms
    {
        Shader* shader = nullptr;
        GLuint programID = 0;
        GLint currUnjitterMatrix = -1;
        GLint prevReprojMatrix = -1;
        GLint prevValid = -1;
    };

    struct TAAUniforms
    {
        Shader* shader = nullptr;
        GLuint programID = 0;
        GLint texelSize = -1;
        GLint historyValid = -1;
        GLint sharpness = -1;
    };

    void RefreshVelocityUniforms();
    void RefreshTAAUniforms();
    void EnsureVelocityFramebuffer(uint32_t width, uint32_t height);
    void EnsureTAAFramebuffers(uint32_t width, uint32_t height);

    Framebuffer m_VelocityFramebuffer;
    Framebuffer m_HistoryFramebuffers[2];
    bool m_VelocityInitialized = false;
    bool m_TAAInitialized = false;
    bool m_HistoryValid = false;
    int m_WriteIndex = 0;

    VelocityUniforms m_VelocityUniforms;
    TAAUniforms m_TAAUniforms;
};

}
