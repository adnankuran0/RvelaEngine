#pragma once
#include "Renderer/RenderPass.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Framebuffer.h"

namespace rv {

class Shader;

class VelocityPass : public RenderPass
{
public:
    const char* GetName() const override { return "VelocityPass"; }
    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
    void RefreshUniforms();
    void EnsureFramebuffers(uint32_t width, uint32_t height);

    Framebuffer m_Framebuffers[2];
    bool m_Initialized = false;
    bool m_PrevDepthValid = false;
    int m_WriteIndex = 0;

    Shader* m_Shader = nullptr;
    GLuint m_ProgramID = 0;
    GLint m_CurrUnjitterMatrix = -1;
    GLint m_PrevReprojMatrix = -1;
    GLint m_PrevValid = -1;
    GLint m_NearPlane = -1;
    GLint m_FarPlane = -1;
};

}
