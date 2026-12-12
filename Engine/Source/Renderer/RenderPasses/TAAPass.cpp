#include "rvelapch.h"
#include "TAAPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/Renderer.h"
#include "Renderer/Camera.h"
#include "Scene/Environment.h"
#include "Core/ProjectManager.h"
#include "Core/Time.h"

using namespace rv;

void TAAPass::RefreshTAAUniforms()
{
    if (!m_TAAUniforms.shader)
        m_TAAUniforms.shader = &ShaderManager::Get("TAA");

    Shader& s = *m_TAAUniforms.shader;
    if (m_TAAUniforms.programID == s.ID)
        return;

    m_TAAUniforms.programID = s.ID;
    m_TAAUniforms.texelSize = s.GetUniformLocation("u_TexelSize");
    m_TAAUniforms.historyValid = s.GetUniformLocation("u_HistoryValid");
    m_TAAUniforms.sharpness = s.GetUniformLocation("u_Sharpness");
}

void TAAPass::RefreshFogUniforms()
{
    if (!m_FogUniforms.shader)
        m_FogUniforms.shader = &ShaderManager::Get("DistanceFog");

    Shader& s = *m_FogUniforms.shader;
    if (m_FogUniforms.programID == s.ID)
        return;

    m_FogUniforms.programID = s.ID;
    m_FogUniforms.fogColor = s.GetUniformLocation("u_FogColor");
    m_FogUniforms.fogDensity = s.GetUniformLocation("u_FogDensity");
    m_FogUniforms.fogStart = s.GetUniformLocation("u_FogStart");
    m_FogUniforms.fogEnd = s.GetUniformLocation("u_FogEnd");
    m_FogUniforms.fogMode = s.GetUniformLocation("u_FogMode");
}

void TAAPass::EnsureTAAFramebuffers(uint32_t width, uint32_t height)
{
    if (!m_TAAInitialized)
    {
        FramebufferDesc desc;
        desc.width = width;
        desc.height = height;
        desc.hasDepth = false;
        desc.colorAttachments = {
            { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
        };
        m_HistoryFramebuffers[0] = Framebuffer(desc);
        m_HistoryFramebuffers[1] = Framebuffer(desc);
        m_TAAInitialized = true;
        m_HistoryValid = false;
    }
    else if (m_HistoryFramebuffers[0].GetWidth() != width || m_HistoryFramebuffers[0].GetHeight() != height)
    {
        m_HistoryFramebuffers[0].Resize(width, height);
        m_HistoryFramebuffers[1].Resize(width, height);
        m_HistoryValid = false;
    }
}

void TAAPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    (void)ctx;
    (void)frame;
    m_HistoryValid = false;
    m_WriteIndex = 0;
}

void TAAPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    (void)frame;
    if (m_TAAInitialized)
    {
        m_HistoryFramebuffers[0].Resize(width, height);
        m_HistoryFramebuffers[1].Resize(width, height);
    }
    m_HistoryValid = false;
}

void TAAPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    auto* screenRes = frame.registry.Get(RenderTargetID::ScreenTexture);
    GLuint i_ScreenTexture = (screenRes && screenRes->id != 0) ? screenRes->id : 0;
    if (i_ScreenTexture == 0 || !ctx.camera)
        return;

    bool useTAA = false;
    float taaSharpness = 0.25f;
    if (ProjectManager::IsProjectLoaded())
    {
        const auto& settings = ProjectManager::GetActiveProject()->GetSettings();
        useTAA = (settings.aaMode == AntiAliasingMode::TAA);
        taaSharpness = settings.taaSharpness;
    }

    GLuint i_DepthTexture = frame.registry.GetID(RenderTargetID::DepthTexture);
    GLuint velocityTex = frame.registry.GetID(RenderTargetID::VelocityTexture);

    if (!useTAA || i_DepthTexture == 0 || velocityTex == 0)
    {
        m_HistoryValid = false;
        frame.registry.Register(RenderTargetID::TAATexture, { RenderResourceType::Texture, i_ScreenTexture });
        return;
    }

    // Apply distance fog before TAA so jittered depth edges are temporally anti-aliased
    if (ctx.environment && ctx.environment->Fog_Enabled)
    {
        GLuint intermediateFBO = frame.registry.GetID(RenderTargetID::IntermediateBuffer);
        if (intermediateFBO != 0)
        {
            const auto& env = *ctx.environment;
            glBindFramebuffer(GL_FRAMEBUFFER, intermediateFBO);
            glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);
            glDisable(GL_DEPTH_TEST);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            RefreshFogUniforms();
            Shader& fogShader = *m_FogUniforms.shader;
            fogShader.use();

            if (m_FogUniforms.fogColor != -1)
                glUniform3f(m_FogUniforms.fogColor, env.Fog_Color.x, env.Fog_Color.y, env.Fog_Color.z);
            if (m_FogUniforms.fogDensity != -1)
                glUniform1f(m_FogUniforms.fogDensity, env.Fog_Density);
            if (m_FogUniforms.fogStart != -1)
                glUniform1f(m_FogUniforms.fogStart, env.Fog_Start);
            if (m_FogUniforms.fogEnd != -1)
                glUniform1f(m_FogUniforms.fogEnd, env.Fog_End);
            if (m_FogUniforms.fogMode != -1)
                glUniform1i(m_FogUniforms.fogMode, env.Fog_Mode);

            glBindSampler(0, 0);
            glBindTextureUnit(0, i_DepthTexture);
            Renderer::DrawFullScreenQuad();

            glDisable(GL_BLEND);
        }
    }

    EnsureTAAFramebuffers(ctx.viewportWidth, ctx.viewportHeight);

    bool prevValid = ctx.camera->prevViewProjValid && (Time::GetDeltaTime() <= 0.1f);

    int readIndex = 1 - m_WriteIndex;
    Framebuffer& writeFBO = m_HistoryFramebuffers[m_WriteIndex];
    Framebuffer& readFBO = m_HistoryFramebuffers[readIndex];

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    writeFBO.BindViewport();
    RefreshTAAUniforms();
    Shader& taaShader = *m_TAAUniforms.shader;
    taaShader.use();

    if (m_TAAUniforms.texelSize != -1)
        glUniform2f(m_TAAUniforms.texelSize, 1.0f / static_cast<float>(ctx.viewportWidth), 1.0f / static_cast<float>(ctx.viewportHeight));
    if (m_TAAUniforms.historyValid != -1)
        glUniform1i(m_TAAUniforms.historyValid, (m_HistoryValid && prevValid) ? 1 : 0);
    if (m_TAAUniforms.sharpness != -1)
        glUniform1f(m_TAAUniforms.sharpness, taaSharpness);

    for (GLuint u = 0; u < 4; ++u)
        glBindSampler(u, 0);

    glBindTextureUnit(0, i_ScreenTexture);
    glBindTextureUnit(1, readFBO.GetColorAttachment(0));
    glBindTextureUnit(2, velocityTex);
    glBindTextureUnit(3, i_DepthTexture);

    Renderer::DrawFullScreenQuad();

    frame.registry.Register(RenderTargetID::TAATexture, { RenderResourceType::Texture, writeFBO.GetColorAttachment(0) });

    m_HistoryValid = true;
    m_WriteIndex = readIndex;

    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
