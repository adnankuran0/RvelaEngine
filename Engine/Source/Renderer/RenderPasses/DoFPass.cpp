#include "rvelapch.h"
#include "DoFPass.h"
#include "Renderer/GPUDebug.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/Camera.h"
#include "Core/Time.h"
#include <algorithm>

using namespace rv;

namespace {

GLuint CreateAutoFocusSSBO()
{
    GLuint ssbo = 0;
    glCreateBuffers(1, &ssbo);
    struct {
        float focusDistance = 10.0f;
        float targetDistance = 10.0f;
        float padding0 = 0.0f;
        float padding1 = 0.0f;
    } initialData;
    glNamedBufferData(ssbo, sizeof(initialData), &initialData, GL_DYNAMIC_DRAW);
    RV_GPU_OBJECT_LABEL(GL_BUFFER, ssbo, "DoFAutoFocusSSBO");
    return ssbo;
}

}

DoFPass::~DoFPass()
{
    if (m_AutoFocusSSBO != 0)
    {
        glDeleteBuffers(1, &m_AutoFocusSSBO);
        m_AutoFocusSSBO = 0;
    }
}

void DoFPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    uint32_t fullW = std::max(1u, ctx.viewportWidth);
    uint32_t fullH = std::max(1u, ctx.viewportHeight);
    uint32_t halfW = std::max(1u, fullW / 2);
    uint32_t halfH = std::max(1u, fullH / 2);

    FramebufferDesc cocDesc;
    cocDesc.width = fullW;
    cocDesc.height = fullH;
    cocDesc.hasDepth = false;
    cocDesc.colorAttachments = {
        { FramebufferTextureFormat::R16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    m_CoCFBO = Framebuffer(cocDesc);

    FramebufferDesc downDesc;
    downDesc.width = halfW;
    downDesc.height = halfH;
    downDesc.hasDepth = false;
    downDesc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge },
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    m_DownsampleFBO = Framebuffer(downDesc);

    FramebufferDesc dilateDesc;
    dilateDesc.width = halfW;
    dilateDesc.height = halfH;
    dilateDesc.hasDepth = false;
    dilateDesc.colorAttachments = {
        { FramebufferTextureFormat::R16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    m_NearDilateH_FBO = Framebuffer(dilateDesc);
    m_NearDilateV_FBO = Framebuffer(dilateDesc);

    FramebufferDesc bokehDesc;
    bokehDesc.width = halfW;
    bokehDesc.height = halfH;
    bokehDesc.hasDepth = false;
    bokehDesc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge },
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    m_BokehFBO = Framebuffer(bokehDesc);

    FramebufferDesc compDesc;
    compDesc.width = fullW;
    compDesc.height = fullH;
    compDesc.hasDepth = false;
    compDesc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    m_CompositeFBO = Framebuffer(compDesc);

    if (m_AutoFocusSSBO == 0)
        m_AutoFocusSSBO = CreateAutoFocusSSBO();
    m_AutoFocusReset = true;

    frame.registry.Register(RenderTargetID::DoFTexture, { RenderResourceType::Texture, m_CompositeFBO.GetColorAttachment(0) });
}

void DoFPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    uint32_t fullW = std::max(1u, width);
    uint32_t fullH = std::max(1u, height);
    uint32_t halfW = std::max(1u, fullW / 2);
    uint32_t halfH = std::max(1u, fullH / 2);

    if (m_CompositeFBO.GetWidth() == fullW && m_CompositeFBO.GetHeight() == fullH)
        return;

    m_CoCFBO.Resize(fullW, fullH);
    m_DownsampleFBO.Resize(halfW, halfH);
    m_NearDilateH_FBO.Resize(halfW, halfH);
    m_NearDilateV_FBO.Resize(halfW, halfH);
    m_BokehFBO.Resize(halfW, halfH);
    m_CompositeFBO.Resize(fullW, fullH);

    frame.registry.Register(RenderTargetID::DoFTexture, { RenderResourceType::Texture, m_CompositeFBO.GetColorAttachment(0) });
}

void DoFPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!ctx.camera || !ctx.environment)
        return;

    auto* taaRes = frame.registry.Get(RenderTargetID::TAATexture);
    auto* screenRes = frame.registry.Get(RenderTargetID::ScreenTexture);
    GLuint i_ScreenTexture = (taaRes && taaRes->id != 0) ? taaRes->id : ((screenRes && screenRes->id != 0) ? screenRes->id : 0);
    if (i_ScreenTexture == 0)
        return;

    auto* depthRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!depthRes || depthRes->id == 0)
    {
        m_AutoFocusReset = true;
        frame.registry.Register(RenderTargetID::DoFTexture, { RenderResourceType::Texture, i_ScreenTexture });
        return;
    }

    auto& env = *ctx.environment;
    if (!env.DoF || env.DoF_MaxBlurRadius <= 0.0f)
    {
        m_AutoFocusReset = true;
        frame.registry.Register(RenderTargetID::DoFTexture, { RenderResourceType::Texture, i_ScreenTexture });
        return;
    }

    if (m_AutoFocusSSBO == 0)
        m_AutoFocusSSBO = CreateAutoFocusSSBO();

    uint32_t fullW = std::max(1u, ctx.viewportWidth);
    uint32_t fullH = std::max(1u, ctx.viewportHeight);
    if (m_CompositeFBO.GetWidth() != fullW || m_CompositeFBO.GetHeight() != fullH)
    {
        OnResize(fullW, fullH, frame);
    }

    GLuint i_DepthTexture = depthRes->id;
    frame.registry.Register(RenderTargetID::DoFTexture, { RenderResourceType::Texture, m_CompositeFBO.GetColorAttachment(0) });

    uint32_t halfW = m_DownsampleFBO.GetWidth();
    uint32_t halfH = m_DownsampleFBO.GetHeight();
    glm::vec2 fullTexelSize(1.0f / static_cast<float>(fullW), 1.0f / static_cast<float>(fullH));
    glm::vec2 halfTexelSize(1.0f / static_cast<float>(halfW), 1.0f / static_cast<float>(halfH));

    glDisable(GL_DEPTH_TEST);
    for (GLuint u = 0; u < 4; ++u)
        glBindSampler(u, 0);

    // 0. GPU Auto-Focus Pass (Compute, zero CPU readback)
    if (env.DoF_AutoFocus)
    {
        Shader& afShader = ShaderManager::Get("DoFAutoFocus");
        afShader.use();
        afShader.setFloat("u_NearPlane", ctx.camera->NearClip);
        afShader.setFloat("u_FarPlane", ctx.camera->FarClip);
        afShader.setFloat("u_DeltaTime", std::clamp(Time::GetDeltaTime(), 0.0001f, 0.1f));
        afShader.setFloat("u_Speed", env.DoF_AutoFocusSpeed);
        afShader.setInt("u_Reset", m_AutoFocusReset ? 1 : 0);

        glBindTextureUnit(0, i_DepthTexture);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_AutoFocusSSBO);
        glDispatchCompute(1, 1, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

        m_AutoFocusReset = false;
    }
    else
    {
        m_AutoFocusReset = true;
    }

    // 1. CoC Pass (Full-Res)
    {
        m_CoCFBO.BindViewport();
        glClear(GL_COLOR_BUFFER_BIT);

        Shader& cocShader = ShaderManager::Get("DoFCoC");
        cocShader.use();
        cocShader.setFloat("u_NearPlane", ctx.camera->NearClip);
        cocShader.setFloat("u_FarPlane", ctx.camera->FarClip);
        cocShader.setFloat("u_FocusDistance", env.DoF_FocusDistance);
        cocShader.setFloat("u_FocusRange", env.DoF_FocusRange);
        cocShader.setFloat("u_NearTransition", env.DoF_NearTransition);
        cocShader.setFloat("u_FarTransition", env.DoF_FarTransition);
        cocShader.setInt("u_UseAutoFocus", env.DoF_AutoFocus ? 1 : 0);

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_AutoFocusSSBO);
        glBindTextureUnit(0, i_DepthTexture);
        Renderer::DrawFullScreenQuad();
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);
    }

    // 2. Downsample & Near/Far Split Pass (Half-Res)
    {
        m_DownsampleFBO.BindViewport();
        glClear(GL_COLOR_BUFFER_BIT);

        Shader& downShader = ShaderManager::Get("DoFDownsample");
        downShader.use();
        downShader.setVec2("u_FullTexelSize", fullTexelSize);

        glBindTextureUnit(0, i_ScreenTexture);
        glBindTextureUnit(1, m_CoCFBO.GetColorAttachment(0));
        Renderer::DrawFullScreenQuad();
    }

    // 3. Near CoC Dilation Pass (Half-Res, Separable H -> V)
    {
        Shader& dilateShader = ShaderManager::Get("DoFNearDilation");
        dilateShader.use();
        dilateShader.setVec2("u_TexelSize", halfTexelSize);
        dilateShader.setFloat("u_MaxBlurRadius", env.DoF_MaxBlurRadius);

        // Horizontal: read alpha from m_DownsampleFBO near attachment
        m_NearDilateH_FBO.BindViewport();
        glClear(GL_COLOR_BUFFER_BIT);
        dilateShader.setVec2("u_Direction", glm::vec2(1.0f, 0.0f));
        dilateShader.setInt("u_ReadAlpha", 1);
        glBindTextureUnit(0, m_DownsampleFBO.GetColorAttachment(1));
        Renderer::DrawFullScreenQuad();

        // Vertical: read red from m_NearDilateH_FBO
        m_NearDilateV_FBO.BindViewport();
        glClear(GL_COLOR_BUFFER_BIT);
        dilateShader.setVec2("u_Direction", glm::vec2(0.0f, 1.0f));
        dilateShader.setInt("u_ReadAlpha", 0);
        glBindTextureUnit(0, m_NearDilateH_FBO.GetColorAttachment(0));
        Renderer::DrawFullScreenQuad();
    }

    // 4. Half-Res Bokeh Gather Pass
    {
        m_BokehFBO.BindViewport();
        glClear(GL_COLOR_BUFFER_BIT);

        Shader& bokehShader = ShaderManager::Get("DoFBokeh");
        bokehShader.use();
        bokehShader.setVec2("u_TexelSize", halfTexelSize);
        bokehShader.setFloat("u_MaxBlurRadius", env.DoF_MaxBlurRadius);

        glBindTextureUnit(0, m_DownsampleFBO.GetColorAttachment(0));
        glBindTextureUnit(1, m_DownsampleFBO.GetColorAttachment(1));
        glBindTextureUnit(2, m_NearDilateV_FBO.GetColorAttachment(0));
        Renderer::DrawFullScreenQuad();
    }

    // 5. Full-Res Composite Pass
    {
        m_CompositeFBO.BindViewport();
        glClear(GL_COLOR_BUFFER_BIT);

        Shader& compShader = ShaderManager::Get("DoFComposite");
        compShader.use();

        glBindTextureUnit(0, i_ScreenTexture);
        glBindTextureUnit(1, m_CoCFBO.GetColorAttachment(0));
        glBindTextureUnit(2, m_BokehFBO.GetColorAttachment(0));
        glBindTextureUnit(3, m_BokehFBO.GetColorAttachment(1));
        Renderer::DrawFullScreenQuad();
    }

    for (GLuint u = 0; u < 4; ++u)
        glBindTextureUnit(u, 0);

    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
