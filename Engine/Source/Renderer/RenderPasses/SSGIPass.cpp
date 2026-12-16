#include "rvelapch.h"
#include "SSGIPass.h"
#include "Renderer/Camera.h"
#include "Renderer/RenderContext.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include "Core/ProjectManager.h"
#include <algorithm>
#include <cmath>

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
    if (m_PyramidFBO != 0)
    {
        glDeleteFramebuffers(1, &m_PyramidFBO);
        m_PyramidFBO = 0;
    }
    if (m_RadiancePyramid != 0)
    {
        glDeleteTextures(1, &m_RadiancePyramid);
        m_RadiancePyramid = 0;
    }
}

void SSGIPass::EnsureRadiancePyramid(uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0)
        return;

    if (m_RadiancePyramid != 0 && m_PyramidFBO != 0 && m_PyramidWidth == width && m_PyramidHeight == height)
        return;

    if (m_PyramidFBO != 0)
    {
        glDeleteFramebuffers(1, &m_PyramidFBO);
        m_PyramidFBO = 0;
    }
    if (m_RadiancePyramid != 0)
    {
        glDeleteTextures(1, &m_RadiancePyramid);
        m_RadiancePyramid = 0;
    }

    m_PyramidWidth = width;
    m_PyramidHeight = height;
    m_PyramidMips = std::clamp(1 + static_cast<int>(std::floor(std::log2(std::max(width, height)))), 1, 5);

    glCreateTextures(GL_TEXTURE_2D, 1, &m_RadiancePyramid);
    glTextureStorage2D(m_RadiancePyramid, m_PyramidMips, GL_RGBA16F, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glTextureParameteri(m_RadiancePyramid, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(m_RadiancePyramid, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(m_RadiancePyramid, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(m_RadiancePyramid, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glCreateFramebuffers(1, &m_PyramidFBO);
    glNamedFramebufferTexture(m_PyramidFBO, GL_COLOR_ATTACHMENT0, m_RadiancePyramid, 0);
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
    auto i_Metallic = frame.registry.GetID(RenderTargetID::MetallicTexture);
    auto screenFBO = frame.registry.Get(RenderTargetID::ScreenBuffer)->id;

    uint32_t pyrW = std::max(1u, ctx.viewportWidth / 2);
    uint32_t pyrH = std::max(1u, ctx.viewportHeight / 2);
    EnsureRadiancePyramid(pyrW, pyrH);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_PyramidFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, pyrW, pyrH,
        GL_COLOR_BUFFER_BIT, GL_LINEAR
    );
    glGenerateTextureMipmap(m_RadiancePyramid);

    // Raymarch at half resolution
    m_SSGIFBO.BindViewport();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    Shader& ssgiShader = ShaderManager::Get("SSGI");
    ssgiShader.use();

    glBindTextureUnit(0, i_Depth);
    glBindTextureUnit(1, i_Normal);
    glBindTextureUnit(2, m_RadiancePyramid);

    ssgiShader.setInt("gDepth", 0);
    ssgiShader.setInt("gNormal", 1);
    ssgiShader.setInt("uScreenTexture", 2);

    ssgiShader.setFloat("u_Radius", env.SSGI_Radius);
    ssgiShader.setFloat("u_Intensity", env.SSGI_Intensity);
    ssgiShader.setInt("u_Steps", steps);
    ssgiShader.setFloat("u_Thickness", 0.5f);
    ssgiShader.setFloat("u_TemporalNoiseOffset", m_Temporal.GetNoiseOffset());
    ssgiShader.setVec2("u_ScreenSize", glm::vec2(static_cast<float>(ctx.viewportWidth), static_cast<float>(ctx.viewportHeight)));
    ssgiShader.setFloat("u_MaxMip", static_cast<float>(m_PyramidMips - 1));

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
    if (i_Metallic != 0)
        glBindTextureUnit(3, i_Metallic);

    blendShader.setInt("u_SSGITexture", 0);
    blendShader.setInt("gDepth", 1);
    blendShader.setInt("gNormal", 2);
    blendShader.setInt("gMetallic", 3);
    blendShader.setVec2("u_TexelSize", glm::vec2(1.0f / static_cast<float>(targetWidth), 1.0f / static_cast<float>(targetHeight)));

    Renderer::DrawFullScreenQuad();

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}
