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
#include <algorithm>
#include <cmath>

using namespace rv;

VelocityPass::~VelocityPass()
{
    if (m_MotionBuffer)
        glDeleteBuffers(1, &m_MotionBuffer);
}

void VelocityPass::UpdateMotion(const RenderFrame& frame, const glm::dmat4& previousVP,
                                const glm::dmat4& inverseVP, bool valid)
{
    m_Current.clear();
    m_Motions.clear();
    auto collect = [&](const auto& commands)
    {
        for (const auto& cmd : commands)
        {
            if (!m_Current.emplace(cmd.entityId, cmd.worldMatrix).second || !valid)
                continue;
            auto it = m_Previous.find(cmd.entityId);
            if (it == m_Previous.end() || it->second == cmd.worldMatrix)
                continue;
            glm::dmat4 world(cmd.worldMatrix);
            double det = glm::determinant(world);
            if (!std::isfinite(det) || std::abs(det) < 1e-15)
                continue;
            auto reprojection = previousVP * glm::dmat4(it->second) * glm::inverse(world) * inverseVP;
            m_Motions.push_back({glm::mat4(reprojection), glm::uvec4(cmd.entityId, 0, 0, 0)});
        }
    };
    collect(frame.opaqueCommands);
    collect(frame.skeletalOpaqueCommands);
    collect(frame.terrainCommands);
    m_Previous.swap(m_Current);
    std::sort(m_Motions.begin(), m_Motions.end(), [](const Motion& a, const Motion& b) {
        return a.entity.x < b.entity.x;
    });
    static_assert(sizeof(Motion) == 80, "Motion must match GLSL std430");
    if (!m_MotionBuffer)
    {
        glCreateBuffers(1, &m_MotionBuffer);
        glNamedBufferData(m_MotionBuffer, sizeof(Motion), nullptr, GL_STREAM_DRAW);
    }
    if (!m_Motions.empty())
        glNamedBufferData(m_MotionBuffer, m_Motions.size() * sizeof(Motion), m_Motions.data(), GL_STREAM_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, m_MotionBuffer);
    glUniform1i(m_MotionCount, static_cast<GLint>(m_Motions.size()));
}

void VelocityPass::RefreshUniforms()
{
    if (!m_Shader)
        m_Shader = &ShaderManager::Get("Velocity");

    if (m_ProgramID == m_Shader->ID)
        return;

    m_ProgramID = m_Shader->ID;
    m_MotionCount = m_Shader->GetUniformLocation("u_MotionCount");
    m_PreviousJitter = m_Shader->GetUniformLocation("u_PreviousJitter");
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
            { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge },
            { FramebufferTextureFormat::R16F, FramebufferFilterMode::Nearest, FramebufferWrapMode::ClampToEdge },
            { FramebufferTextureFormat::R32UI, FramebufferFilterMode::Nearest, FramebufferWrapMode::ClampToEdge }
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
    Camera::ApplyProjectionJitter(jitteredProj, ctx.camera->jitterOffset);

    glm::dmat4 currViewProj = unjitteredProj * view;
    glm::dmat4 invJitteredViewProj = glm::inverse(jitteredProj * view);
    glm::mat4 currUnjitterMatrix = glm::mat4(currViewProj * invJitteredViewProj);
    glm::mat4 prevReprojMatrix = glm::mat4(glm::dmat4(ctx.camera->prevViewProj) * invJitteredViewProj);

    bool prevValid = m_PrevDepthValid && ctx.camera->prevViewProjValid && (Time::GetDeltaTime() <= 0.1f);

    int readIndex = 1 - m_WriteIndex;
    Framebuffer& writeFBO = m_Framebuffers[m_WriteIndex];
    Framebuffer& readFBO = m_Framebuffers[readIndex];

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    writeFBO.BindViewport();
    RefreshUniforms();
    m_Shader->use();
    UpdateMotion(frame, glm::dmat4(ctx.camera->prevViewProj), invJitteredViewProj, prevValid);
    glUniform2fv(m_PreviousJitter, 1, glm::value_ptr(ctx.camera->prevJitterOffset));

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

    for (GLuint unit = 0; unit < 4; ++unit)
        glBindSampler(unit, 0);
    glBindTextureUnit(0, i_DepthTexture);
    glBindTextureUnit(1, frame.registry.GetID(RenderTargetID::EntityTexture));
    glBindTextureUnit(2, readFBO.GetColorAttachment(2));
    glBindTextureUnit(3, readFBO.GetColorAttachment(1));
    Renderer::DrawFullScreenQuad();
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, 0);

    frame.registry.Register(RenderTargetID::VelocityTexture, { RenderResourceType::Texture, writeFBO.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::CurrLinearDepthTexture, { RenderResourceType::Texture, writeFBO.GetColorAttachment(1) });
    frame.registry.Register(RenderTargetID::PrevLinearDepthTexture, { RenderResourceType::Texture, (m_PrevDepthValid && prevValid) ? readFBO.GetColorAttachment(1) : 0 });

    m_PrevDepthValid = true;
    m_WriteIndex = readIndex;

    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
