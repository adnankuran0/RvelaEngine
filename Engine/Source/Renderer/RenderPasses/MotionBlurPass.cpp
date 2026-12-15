#include "rvelapch.h"
#include "MotionBlurPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/Camera.h"
#include "Core/Time.h"
#include "Core/ProjectManager.h"

using namespace rv;

void MotionBlurPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = ctx.viewportWidth;
    desc.height = ctx.viewportHeight;
    desc.hasDepth = false;
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };

    m_Framebuffer = Framebuffer(desc);
    frame.registry.Register(RenderTargetID::MotionBlurTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}

void MotionBlurPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_Framebuffer.GetWidth() == width && m_Framebuffer.GetHeight() == height)
        return;

    m_Framebuffer.Resize(width, height);
    frame.registry.Register(RenderTargetID::MotionBlurTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}

void MotionBlurPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!ctx.camera)
        return;

    auto* dofRes = frame.registry.Get(RenderTargetID::DoFTexture);
    auto* taaRes = frame.registry.Get(RenderTargetID::TAATexture);
    auto* screenRes = frame.registry.Get(RenderTargetID::ScreenTexture);
    GLuint i_ScreenTexture = (dofRes && dofRes->id != 0) ? dofRes->id : ((taaRes && taaRes->id != 0) ? taaRes->id : ((screenRes && screenRes->id != 0) ? screenRes->id : 0));
    if (i_ScreenTexture == 0)
        return;

    auto* depthRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!depthRes || depthRes->id == 0)
        return;

    GLuint i_DepthTexture = depthRes->id;
    GLuint i_VelocityTexture = frame.registry.GetID(RenderTargetID::VelocityTexture);

    auto& env = *ctx.environment;

    if (!env.MotionBlur || env.MotionBlur_Intensity <= 0.0f || i_VelocityTexture == 0)
    {
        frame.registry.Register(RenderTargetID::MotionBlurTexture, { RenderResourceType::Texture, i_ScreenTexture });
        return;
    }

    if (m_Framebuffer.GetWidth() != ctx.viewportWidth || m_Framebuffer.GetHeight() != ctx.viewportHeight)
    {
        OnResize(ctx.viewportWidth, ctx.viewportHeight, frame);
    }

    frame.registry.Register(RenderTargetID::MotionBlurTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });

    glDisable(GL_DEPTH_TEST);
    m_Framebuffer.BindViewport();
    glClear(GL_COLOR_BUFFER_BIT);

    Shader& mbShader = ShaderManager::Get("MotionBlur");
    mbShader.use();

    int samples = env.MotionBlur_Samples;
    if (ProjectManager::IsProjectLoaded())
        samples = ProjectManager::GetActiveProject()->GetSettings().motionBlurSamples;

    mbShader.setVec2("u_TexelSize", glm::vec2(1.0f / static_cast<float>(ctx.viewportWidth), 1.0f / static_cast<float>(ctx.viewportHeight)));
    mbShader.setFloat("u_Intensity", env.MotionBlur_Intensity);
    mbShader.setInt("u_Samples", samples);
    mbShader.setFloat("u_MaxVelocity", env.MotionBlur_MaxVelocity);
    mbShader.setFloat("u_NearPlane", ctx.camera->NearClip);
    mbShader.setFloat("u_FarPlane", ctx.camera->FarClip);

    for (GLuint u = 0; u < 3; ++u)
        glBindSampler(u, 0);

    glBindTextureUnit(0, i_ScreenTexture);
    glBindTextureUnit(1, i_DepthTexture);
    glBindTextureUnit(2, i_VelocityTexture);

    Renderer::DrawFullScreenQuad();

    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
