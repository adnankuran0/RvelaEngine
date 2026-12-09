#include "rvelapch.h"
#include "TAAPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/Renderer.h"
#include "Renderer/Camera.h"
#include "Scene/Environment.h"
#include "Core/ProjectManager.h"
#include "Core/Time.h"
#include <glm/gtc/type_ptr.hpp>

using namespace rv;

void TAAPass::RefreshVelocityUniforms()
{
    if (!m_VelocityUniforms.shader)
        m_VelocityUniforms.shader = &ShaderManager::Get("Velocity");

    Shader& s = *m_VelocityUniforms.shader;
    if (m_VelocityUniforms.programID == s.ID)
        return;

    m_VelocityUniforms.programID = s.ID;
    m_VelocityUniforms.currUnjitterMatrix = s.GetUniformLocation("u_CurrUnjitterMatrix");
    m_VelocityUniforms.prevReprojMatrix = s.GetUniformLocation("u_PrevReprojMatrix");
    m_VelocityUniforms.prevValid = s.GetUniformLocation("u_PrevValid");
}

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

void TAAPass::EnsureVelocityFramebuffer(uint32_t width, uint32_t height)
{
    if (!m_VelocityInitialized)
    {
        FramebufferDesc desc;
        desc.width = width;
        desc.height = height;
        desc.hasDepth = false;
        desc.colorAttachments = {
            { FramebufferTextureFormat::RG16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
        };
        m_VelocityFramebuffer = Framebuffer(desc);
        m_VelocityInitialized = true;
    }
    else if (m_VelocityFramebuffer.GetWidth() != width || m_VelocityFramebuffer.GetHeight() != height)
    {
        m_VelocityFramebuffer.Resize(width, height);
    }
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
    if (m_VelocityInitialized)
        m_VelocityFramebuffer.Resize(width, height);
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

    bool useMotionBlur = (ctx.environment && ctx.environment->MotionBlur && ctx.environment->MotionBlur_Intensity > 0.0f);

    if (!useTAA && !useMotionBlur)
    {
        m_HistoryValid = false;
        frame.registry.Register(RenderTargetID::TAATexture, { RenderResourceType::Texture, i_ScreenTexture });
        return;
    }

    GLuint i_DepthTexture = frame.registry.GetID(RenderTargetID::DepthTexture);
    if (i_DepthTexture == 0)
    {
        m_HistoryValid = false;
        frame.registry.Register(RenderTargetID::TAATexture, { RenderResourceType::Texture, i_ScreenTexture });
        return;
    }

    EnsureVelocityFramebuffer(ctx.viewportWidth, ctx.viewportHeight);

    glm::mat4 view = ctx.camera->GetViewMatrix();
    glm::mat4 unjitteredProj = ctx.camera->GetProjectionMatrix();
    glm::mat4 jitteredProj = unjitteredProj;
    jitteredProj[2][0] += ctx.camera->jitterOffset.x;
    jitteredProj[2][1] += ctx.camera->jitterOffset.y;

    glm::mat4 currViewProj = unjitteredProj * view;
    glm::mat4 invJitteredViewProj = glm::inverse(jitteredProj * view);
    glm::mat4 currUnjitterMatrix = currViewProj * invJitteredViewProj;
    glm::mat4 prevReprojMatrix = ctx.camera->prevViewProj * invJitteredViewProj;

    bool prevValid = ctx.camera->prevViewProjValid && (Time::GetDeltaTime() <= 0.1f);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    m_VelocityFramebuffer.BindViewport();
    RefreshVelocityUniforms();
    Shader& velShader = *m_VelocityUniforms.shader;
    velShader.use();

    if (m_VelocityUniforms.currUnjitterMatrix != -1)
        glUniformMatrix4fv(m_VelocityUniforms.currUnjitterMatrix, 1, GL_FALSE, glm::value_ptr(currUnjitterMatrix));
    if (m_VelocityUniforms.prevReprojMatrix != -1)
        glUniformMatrix4fv(m_VelocityUniforms.prevReprojMatrix, 1, GL_FALSE, glm::value_ptr(prevReprojMatrix));
    if (m_VelocityUniforms.prevValid != -1)
        glUniform1i(m_VelocityUniforms.prevValid, prevValid ? 1 : 0);

    glBindSampler(0, 0);
    glBindTextureUnit(0, i_DepthTexture);
    Renderer::DrawFullScreenQuad();

    GLuint velocityTex = m_VelocityFramebuffer.GetColorAttachment(0);
    frame.registry.Register(RenderTargetID::VelocityTexture, { RenderResourceType::Texture, velocityTex });

    if (!useTAA)
    {
        m_HistoryValid = false;
        frame.registry.Register(RenderTargetID::TAATexture, { RenderResourceType::Texture, i_ScreenTexture });
        glEnable(GL_DEPTH_TEST);
        Framebuffer::BindDefault();
        return;
    }

    EnsureTAAFramebuffers(ctx.viewportWidth, ctx.viewportHeight);

    int readIndex = 1 - m_WriteIndex;
    Framebuffer& writeFBO = m_HistoryFramebuffers[m_WriteIndex];
    Framebuffer& readFBO = m_HistoryFramebuffers[readIndex];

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
