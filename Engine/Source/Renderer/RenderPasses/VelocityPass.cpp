#include "rvelapch.h"
#include "VelocityPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/Renderer.h"
#include "Renderer/Camera.h"
#include "Scene/Environment.h"
#include "Core/ProjectManager.h"
#include "Core/Time.h"
#include <glm/gtc/type_ptr.hpp>

using namespace rv;

void VelocityPass::RefreshUniforms()
{
    if (!m_Shader)
        m_Shader = &ShaderManager::Get("Velocity");

    if (m_ProgramID == m_Shader->ID)
        return;

    m_ProgramID = m_Shader->ID;
    m_CurrUnjitterMatrix = m_Shader->GetUniformLocation("u_CurrUnjitterMatrix");
    m_PrevReprojMatrix = m_Shader->GetUniformLocation("u_PrevReprojMatrix");
    m_PrevValid = m_Shader->GetUniformLocation("u_PrevValid");
    m_NearPlane = m_Shader->GetUniformLocation("u_NearPlane");
    m_FarPlane = m_Shader->GetUniformLocation("u_FarPlane");
}

void VelocityPass::EnsureFramebuffers(uint32_t width, uint32_t height)
{
    if (!m_Initialized)
    {
        FramebufferDesc desc;
        desc.width = width;
        desc.height = height;
        desc.hasDepth = false;
        desc.colorAttachments = {
            { FramebufferTextureFormat::RG16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge },
            { FramebufferTextureFormat::R16F,  FramebufferFilterMode::Nearest, FramebufferWrapMode::ClampToEdge }
        };
        m_Framebuffers[0] = Framebuffer(desc);
        m_Framebuffers[1] = Framebuffer(desc);
        m_Initialized = true;
        m_PrevDepthValid = false;
    }
    else if (m_Framebuffers[0].GetWidth() != width || m_Framebuffers[0].GetHeight() != height)
    {
        m_Framebuffers[0].Resize(width, height);
        m_Framebuffers[1].Resize(width, height);
        m_PrevDepthValid = false;
    }
}

void VelocityPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    (void)ctx;
    (void)frame;
    m_PrevDepthValid = false;
    m_WriteIndex = 0;
}

void VelocityPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    (void)frame;
    if (m_Initialized)
    {
        m_Framebuffers[0].Resize(width, height);
        m_Framebuffers[1].Resize(width, height);
    }
    m_PrevDepthValid = false;
}

void VelocityPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!ctx.camera)
        return;

    bool needsVelocity = false;
    if (ProjectManager::IsProjectLoaded())
    {
        const auto& settings = ProjectManager::GetActiveProject()->GetSettings();
        needsVelocity = (settings.aaMode == AntiAliasingMode::TAA) || settings.temporalDenoising;
    }
    if (!needsVelocity && ctx.environment)
    {
        needsVelocity = ctx.environment->MotionBlur && ctx.environment->MotionBlur_Intensity > 0.0f;
    }

    if (!needsVelocity)
    {
        m_PrevDepthValid = false;
        return;
    }

    GLuint i_DepthTexture = frame.registry.GetID(RenderTargetID::DepthTexture);
    if (i_DepthTexture == 0)
        return;

    EnsureFramebuffers(ctx.viewportWidth, ctx.viewportHeight);

    glm::dmat4 view = glm::dmat4(ctx.camera->GetViewMatrix());
    glm::dmat4 unjitteredProj = glm::dmat4(ctx.camera->GetProjectionMatrix());
    glm::dmat4 jitteredProj = unjitteredProj;
    jitteredProj[2][0] += static_cast<double>(ctx.camera->jitterOffset.x);
    jitteredProj[2][1] += static_cast<double>(ctx.camera->jitterOffset.y);

    glm::dmat4 currViewProj = unjitteredProj * view;
    glm::dmat4 invJitteredViewProj = glm::inverse(jitteredProj * view);
    glm::mat4 currUnjitterMatrix = glm::mat4(currViewProj * invJitteredViewProj);
    glm::mat4 prevReprojMatrix = glm::mat4(glm::dmat4(ctx.camera->prevViewProj) * invJitteredViewProj);

    bool prevValid = ctx.camera->prevViewProjValid && (Time::GetDeltaTime() <= 0.1f);

    int readIndex = 1 - m_WriteIndex;
    Framebuffer& writeFBO = m_Framebuffers[m_WriteIndex];
    Framebuffer& readFBO = m_Framebuffers[readIndex];

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    writeFBO.BindViewport();
    RefreshUniforms();
    m_Shader->use();

    if (m_CurrUnjitterMatrix != -1)
        glUniformMatrix4fv(m_CurrUnjitterMatrix, 1, GL_FALSE, glm::value_ptr(currUnjitterMatrix));
    if (m_PrevReprojMatrix != -1)
        glUniformMatrix4fv(m_PrevReprojMatrix, 1, GL_FALSE, glm::value_ptr(prevReprojMatrix));
    if (m_PrevValid != -1)
        glUniform1i(m_PrevValid, prevValid ? 1 : 0);
    if (m_NearPlane != -1)
        glUniform1f(m_NearPlane, ctx.camera->NearClip);
    if (m_FarPlane != -1)
        glUniform1f(m_FarPlane, ctx.camera->FarClip);

    glBindSampler(0, 0);
    glBindTextureUnit(0, i_DepthTexture);
    Renderer::DrawFullScreenQuad();

    frame.registry.Register(RenderTargetID::VelocityTexture, { RenderResourceType::Texture, writeFBO.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::CurrLinearDepthTexture, { RenderResourceType::Texture, writeFBO.GetColorAttachment(1) });
    frame.registry.Register(RenderTargetID::PrevLinearDepthTexture, { RenderResourceType::Texture, (m_PrevDepthValid && prevValid) ? readFBO.GetColorAttachment(1) : 0 });

    m_PrevDepthValid = true;
    m_WriteIndex = readIndex;

    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
