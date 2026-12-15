#include "rvelapch.h"
#include "BrightPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderFrame.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"

using namespace rv;

void BrightPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = ctx.viewportWidth / 2;
    desc.height = ctx.viewportHeight / 2;
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGB16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    desc.hasDepth = false;

    m_Framebuffer = Framebuffer(desc);

    frame.registry.Register(RenderTargetID::BrightTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}

void BrightPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    uint32_t targetWidth = std::max(1u, width / 2);
    uint32_t targetHeight = std::max(1u, height / 2);
    if (m_Framebuffer.GetWidth() == targetWidth && m_Framebuffer.GetHeight() == targetHeight)
        return;

    m_Framebuffer.Resize(targetWidth, targetHeight);
    frame.registry.Register(RenderTargetID::BrightTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}

void BrightPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!ctx.environment->Bloom) return;

    uint32_t targetWidth = std::max(1u, ctx.viewportWidth / 2);
    uint32_t targetHeight = std::max(1u, ctx.viewportHeight / 2);
    if (m_Framebuffer.GetWidth() != targetWidth || m_Framebuffer.GetHeight() != targetHeight)
    {
        OnResize(ctx.viewportWidth, ctx.viewportHeight, frame);
    }

    auto* dofRes = frame.registry.Get(RenderTargetID::DoFTexture);
    auto* taaRes = frame.registry.Get(RenderTargetID::TAATexture);
    auto i_ScreenTexture = (dofRes && dofRes->id != 0) ? dofRes->id : ((taaRes && taaRes->id != 0) ? taaRes->id : frame.registry.Get(RenderTargetID::ScreenTexture)->id);
    auto& env = *ctx.environment;

    glDisable(GL_DEPTH_TEST);

    Shader& brightShader = ShaderManager::Get("Bright");
    brightShader.use();

    brightShader.setInt("hdrTexture", 0);
    brightShader.setFloat("threshold", env.Bloom_Treshold);
    brightShader.setFloat("knee", env.Bloom_Knee);

    glBindSampler(0, 0);
    glBindTextureUnit(0, i_ScreenTexture);

    m_Framebuffer.BindViewport();
    glClear(GL_COLOR_BUFFER_BIT);

    Renderer::DrawFullScreenQuad();

    glBindTextureUnit(0, 0);
    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}