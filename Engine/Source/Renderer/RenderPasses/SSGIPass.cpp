#include "rvelapch.h"
#include "SSGIPass.h"
#include "Renderer/Camera.h"
#include "Renderer/RenderContext.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include "Core/ProjectManager.h"

using namespace rv;

void SSGIPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    m_HalfResolution = true;
    if (ProjectManager::IsProjectLoaded())
        m_HalfResolution = ProjectManager::GetActiveProject()->GetSettings().ssgiHalfResolution;
    else if (ctx.environment)
        m_HalfResolution = ctx.environment->SSGI_HalfResolution;

    uint32_t targetWidth = m_HalfResolution ? std::max(1u, ctx.viewportWidth / 2) : std::max(1u, ctx.viewportWidth);
    uint32_t targetHeight = m_HalfResolution ? std::max(1u, ctx.viewportHeight / 2) : std::max(1u, ctx.viewportHeight);

    FramebufferDesc desc;
    desc.width = targetWidth;
    desc.height = targetHeight;
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGB16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    desc.hasDepth = false;

    m_SSGIFBO = Framebuffer(desc);

    frame.registry.Register(RenderTargetID::SSGITexture, { RenderResourceType::Texture, m_SSGIFBO.GetColorAttachment(0) });
}

void SSGIPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    uint32_t targetWidth = m_HalfResolution ? std::max(1u, width / 2) : std::max(1u, width);
    uint32_t targetHeight = m_HalfResolution ? std::max(1u, height / 2) : std::max(1u, height);

    if (m_SSGIFBO.GetWidth() == targetWidth && m_SSGIFBO.GetHeight() == targetHeight)
        return;

    m_SSGIFBO.Resize(targetWidth, targetHeight);
    frame.registry.Register(RenderTargetID::SSGITexture, { RenderResourceType::Texture, m_SSGIFBO.GetColorAttachment(0) });
}

SSGIPass::~SSGIPass()
{
}

void SSGIPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!ctx.environment->SSGI) return;

    bool halfRes = m_HalfResolution;
    int steps = ctx.environment->SSGI_Steps;
    if (ProjectManager::IsProjectLoaded())
    {
        const auto& s = ProjectManager::GetActiveProject()->GetSettings();
        halfRes = s.ssgiHalfResolution;
        steps = s.ssgiSteps;
    }
    else if (ctx.environment)
    {
        halfRes = ctx.environment->SSGI_HalfResolution;
    }

    if (halfRes != m_HalfResolution)
    {
        m_HalfResolution = halfRes;
    }
    uint32_t targetWidth = m_HalfResolution ? std::max(1u, ctx.viewportWidth / 2) : std::max(1u, ctx.viewportWidth);
    uint32_t targetHeight = m_HalfResolution ? std::max(1u, ctx.viewportHeight / 2) : std::max(1u, ctx.viewportHeight);

    if (m_SSGIFBO.GetWidth() != targetWidth || m_SSGIFBO.GetHeight() != targetHeight)
    {
        m_SSGIFBO.Resize(targetWidth, targetHeight);
        frame.registry.Register(RenderTargetID::SSGITexture, { RenderResourceType::Texture, m_SSGIFBO.GetColorAttachment(0) });
    }

    auto& env = *ctx.environment;

    auto i_Depth = frame.registry.Get(RenderTargetID::DepthTexture)->id;
    auto i_Normal = frame.registry.Get(RenderTargetID::NormalTexture)->id;
    auto i_Screen = frame.registry.Get(RenderTargetID::ScreenTexture)->id;
    auto screenFBO = frame.registry.Get(RenderTargetID::ScreenBuffer)->id;
    auto intermediateFBO = frame.registry.Get(RenderTargetID::IntermediateBuffer)->id;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST
    );

    // Raymarch at half resolution
    m_SSGIFBO.BindViewport();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    Shader& ssgiShader = ShaderManager::Get("SSGI");
    ssgiShader.use();

    glBindTextureUnit(0, i_Depth);
    glBindTextureUnit(1, i_Normal);
    glBindTextureUnit(2, i_Screen);

    ssgiShader.setInt("gDepth", 0);
    ssgiShader.setInt("gNormal", 1);
    ssgiShader.setInt("uScreenTexture", 2);

    ssgiShader.setFloat("u_Radius", env.SSGI_Radius);
    ssgiShader.setFloat("u_Intensity", env.SSGI_Intensity);
    ssgiShader.setInt("u_Steps", steps);
    ssgiShader.setFloat("u_Thickness", 0.5f);
    ssgiShader.setFloat("u_TemporalNoiseOffset", m_Temporal.GetNoiseOffset());

    Renderer::DrawFullScreenQuad();

    GLuint ssgiTex = m_Temporal.Execute(
        m_SSGIFBO.GetColorAttachment(0),
        targetWidth, targetHeight,
        FramebufferTextureFormat::RGBA16F,
        frame, 0.90f, 0.06f, 1.5f);
    frame.registry.Register(RenderTargetID::SSGITexture, { RenderResourceType::Texture, ssgiTex });

    // Blur and additive blend back to ScreenBuffer
    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE); // Add indirect diffuse radiance
    glBlendEquation(GL_FUNC_ADD);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    Shader& blendShader = ShaderManager::Get("SSGIBlend");
    blendShader.use();

    glBindTextureUnit(0, ssgiTex);
    glBindTextureUnit(1, i_Depth);
    glBindTextureUnit(2, i_Normal);

    blendShader.setInt("u_SSGITexture", 0);
    blendShader.setInt("gDepth", 1);
    blendShader.setInt("gNormal", 2);
    blendShader.setVec2("u_TexelSize", glm::vec2(1.0f / static_cast<float>(targetWidth), 1.0f / static_cast<float>(targetHeight)));

    Renderer::DrawFullScreenQuad();

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}
