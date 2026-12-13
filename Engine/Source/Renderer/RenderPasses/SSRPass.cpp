#include "rvelapch.h"
#include "SSRPass.h"
#include "Core/Time.h"
#include "Renderer/Camera.h" 
#include "Renderer/RenderContext.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include "Core/ProjectManager.h"

using namespace rv;

void SSRPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    glGenFramebuffers(1, &ssrFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, ssrFBO);

    glGenTextures(1, &o_SsrTexture);
    glBindTexture(GL_TEXTURE_2D, o_SsrTexture);

    m_HalfResolution = true;
    if (ProjectManager::IsProjectLoaded())
        m_HalfResolution = ProjectManager::GetActiveProject()->GetSettings().ssrHalfResolution;
    else if (ctx.environment)
        m_HalfResolution = ctx.environment->SSR_HalfResolution;

    uint32_t w = m_HalfResolution ? std::max(1u, ctx.viewportWidth / 2) : std::max(1u, ctx.viewportWidth);
    uint32_t h = m_HalfResolution ? std::max(1u, ctx.viewportHeight / 2) : std::max(1u, ctx.viewportHeight);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, o_SsrTexture, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        LOG_WARN("SSR framebuffer not complete!");

    m_CurrentWidth = w;
    m_CurrentHeight = h;

    frame.registry.Register(RenderTargetID::SSRTexture, { RenderResourceType::Texture, o_SsrTexture });
}

void SSRPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    uint32_t w = m_HalfResolution ? std::max(1u, width / 2) : std::max(1u, width);
    uint32_t h = m_HalfResolution ? std::max(1u, height / 2) : std::max(1u, height);

    if (w == m_CurrentWidth && h == m_CurrentHeight)
        return;

    m_CurrentWidth = w;
    m_CurrentHeight = h;

    if (o_SsrTexture != 0)
    {
        glBindTexture(GL_TEXTURE_2D, o_SsrTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_FLOAT, NULL);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    frame.registry.Register(RenderTargetID::SSRTexture, { RenderResourceType::Texture, o_SsrTexture });
}

SSRPass::~SSRPass()
{
    glDeleteTextures(1, &o_SsrTexture);
    glDeleteFramebuffers(1, &ssrFBO);
}

void SSRPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!ctx.environment->SSR) return;

    bool halfRes = m_HalfResolution;
    int maxSteps = ctx.environment->SSR_MaxSteps;
    if (ProjectManager::IsProjectLoaded())
    {
        const auto& s = ProjectManager::GetActiveProject()->GetSettings();
        halfRes = s.ssrHalfResolution;
        maxSteps = s.ssrMaxSteps;
    }
    else if (ctx.environment)
    {
        halfRes = ctx.environment->SSR_HalfResolution;
    }

    if (halfRes != m_HalfResolution)
    {
        m_HalfResolution = halfRes;
    }
    uint32_t targetWidth = m_HalfResolution ? std::max(1u, ctx.viewportWidth / 2) : std::max(1u, ctx.viewportWidth);
    uint32_t targetHeight = m_HalfResolution ? std::max(1u, ctx.viewportHeight / 2) : std::max(1u, ctx.viewportHeight);

    if (m_CurrentWidth != targetWidth || m_CurrentHeight != targetHeight)
    {
        m_CurrentWidth = targetWidth;
        m_CurrentHeight = targetHeight;
        if (o_SsrTexture != 0)
        {
            glBindTexture(GL_TEXTURE_2D, o_SsrTexture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)targetWidth, (GLsizei)targetHeight, 0, GL_RGBA, GL_FLOAT, NULL);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
    }

    auto& env = *ctx.environment;

    auto* depthRes = frame.registry.Get(RenderTargetID::DepthTexture);
    auto* normalRes = frame.registry.Get(RenderTargetID::NormalTexture);
    auto* roughRes = frame.registry.Get(RenderTargetID::RoughnessTexture);
    auto* metalRes = frame.registry.Get(RenderTargetID::MetallicTexture);
    auto* screenRes = frame.registry.Get(RenderTargetID::ScreenTexture);
    auto* skyboxRes = frame.registry.Get(RenderTargetID::SkyboxTexture);
    auto* screenFboRes = frame.registry.Get(RenderTargetID::ScreenBuffer);
    auto* interFboRes = frame.registry.Get(RenderTargetID::IntermediateBuffer);

    if (!depthRes || !normalRes || !roughRes || !metalRes || !screenRes || !screenFboRes || !interFboRes)
        return;

    auto i_Depth = depthRes->id;
    auto i_Normal = normalRes->id;
    auto i_Roughness = roughRes->id;
    auto i_Metallic = metalRes->id;
    auto i_Screen = screenRes->id;
    auto i_Skybox = skyboxRes ? skyboxRes->id : 0;
    auto screenFBO = screenFboRes->id;
    auto intermediateFBO = interFboRes->id;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST
    );

    Shader& ssrShader = ShaderManager::Get("SSR");
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, ssrFBO);
    glViewport(0, 0, (GLsizei)targetWidth, (GLsizei)targetHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ssrShader.use();

    for (GLuint unit = 0; unit <= 5; ++unit)
        glBindSampler(unit, 0);

    glBindTextureUnit(0, i_Depth);
    glBindTextureUnit(1, i_Normal);
    glBindTextureUnit(2, i_Roughness);
    glBindTextureUnit(3, i_Metallic);
    glBindTextureUnit(4, i_Screen);
    glBindTextureUnit(5, i_Skybox);

    ssrShader.setInt("uDepthTexture", 0);
    ssrShader.setInt("uNormalTexture", 1);
    ssrShader.setInt("uRoughnessTexture", 2);
    ssrShader.setInt("uMetallicTexture", 3);
    ssrShader.setInt("uScreenTexture", 4);
    ssrShader.setInt("uSkybox", 5);

    ssrShader.setInt("uMaxSteps", maxSteps);
    ssrShader.setFloat("uMaxDistance", env.SSR_MaxDistance);
    ssrShader.setFloat("uThickness", env.SSR_Thickness);
    ssrShader.setFloat("uEdgeFade", env.SSR_EdgeFade);
    ssrShader.setFloat("uMaxRoughness", env.SSR_MaxRoughness);

    Renderer::DrawFullScreenQuad();

    GLuint ssrTex = m_Temporal.Execute(
        o_SsrTexture,
        targetWidth, targetHeight,
        FramebufferTextureFormat::RGBA16F,
        frame, 0.85f, 0.05f, 1.25f);
    frame.registry.Register(RenderTargetID::SSRTexture, { RenderResourceType::Texture, ssrTex });

    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquation(GL_FUNC_ADD);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    Shader& blendShader = ShaderManager::Get("SSRBlend");
    blendShader.use();
    blendShader.setInt("u_SSRTexture", 0);
    glBindSampler(0, 0);
    glBindTextureUnit(0, ssrTex);

    Renderer::DrawFullScreenQuad();

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST
    );

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    frame.registry.Register(RenderTargetID::SSRTexture, { RenderResourceType::Texture, o_SsrTexture });
}