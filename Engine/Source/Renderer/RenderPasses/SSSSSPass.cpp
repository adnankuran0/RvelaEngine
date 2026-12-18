#include "rvelapch.h"
#include "SSSSSPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"

using namespace rv;

void SSSSSPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = ctx.viewportWidth;
    desc.height = ctx.viewportHeight;
    desc.colorAttachments = { { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear } };
    desc.hasDepth = false;
    m_TempFramebuffer = Framebuffer(desc);
}

void SSSSSPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_TempFramebuffer.GetWidth() == width && m_TempFramebuffer.GetHeight() == height)
        return;

    m_TempFramebuffer.Resize(width, height);
}

void SSSSSPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!frame.hasSubsurfaceScattering)
        return;

    auto& registry = frame.registry;
    GLuint screenFBO = registry.GetID(RenderTargetID::ScreenBuffer);
    GLuint intermediateFBO = registry.GetID(RenderTargetID::IntermediateBuffer);
    GLuint screenTex = registry.GetID(RenderTargetID::ScreenTexture);
    GLuint depthTex = registry.GetID(RenderTargetID::DepthTexture);
    GLuint sssTex = registry.GetID(RenderTargetID::SSSTexture);

    if (screenFBO == 0 || intermediateFBO == 0 || screenTex == 0 || depthTex == 0 || sssTex == 0)
        return;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST
    );

    auto& state = frame.stateCache;
    state.SetDepthTest(false);
    state.SetDepthWrite(false);
    state.SetBlend(false);
    state.SetCullMode(CullMode::Back);
    state.SetWireframe(false);

    Shader& ssssShader = ShaderManager::Get("SSSSS");
    ssssShader.use();
    ssssShader.setInt("u_ColorTexture", 0);
    ssssShader.setInt("u_DepthTexture", 1);
    ssssShader.setInt("u_SSSTexture", 2);

    glBindSampler(0, 0);
    glBindSampler(1, 0);
    glBindSampler(2, 0);

    glBindTextureUnit(1, depthTex);
    glBindTextureUnit(2, sssTex);

    m_TempFramebuffer.BindViewport();
    glBindTextureUnit(0, screenTex);
    ssssShader.setVec2("u_Direction", glm::vec2(1.0f, 0.0f));
    ssssShader.setInt("u_PassIndex", 0);
    Renderer::DrawFullScreenQuad();

    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);
    glBindTextureUnit(0, m_TempFramebuffer.GetColorAttachment(0));
    ssssShader.setVec2("u_Direction", glm::vec2(0.0f, 1.0f));
    ssssShader.setInt("u_PassIndex", 1);
    Renderer::DrawFullScreenQuad();

    glBindTextureUnit(0, 0);
    glBindTextureUnit(1, 0);
    glBindTextureUnit(2, 0);

    state.SetDepthTest(true);
    state.SetDepthWrite(true);
    state.Reset();
}
