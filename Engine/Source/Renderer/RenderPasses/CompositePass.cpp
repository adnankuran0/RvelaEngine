#include "rvelapch.h"
#include "CompositePass.h"
#include "Core/Time.h"
#include "Renderer/GPUDebug.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/TextureCache.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TextureAsset.h"
#include "Core/ProjectManager.h"
#include <algorithm>

using namespace rv;

CompositePass::~CompositePass()
{
    if (m_AutoExposureSSBO != 0)
    {
        glDeleteBuffers(1, &m_AutoExposureSSBO);
        m_AutoExposureSSBO = 0;
    }
}

void CompositePass::RefreshAutoExposureUniforms()
{
    if (!m_AutoExposureUniforms.shader)
        m_AutoExposureUniforms.shader = &ShaderManager::Get("AutoExposure");

    Shader& s = *m_AutoExposureUniforms.shader;
    if (m_AutoExposureUniforms.programID == s.ID)
        return;

    m_AutoExposureUniforms.programID = s.ID;
    m_AutoExposureUniforms.deltaTime = s.GetUniformLocation("u_DeltaTime");
    m_AutoExposureUniforms.minExposure = s.GetUniformLocation("u_MinExposure");
    m_AutoExposureUniforms.maxExposure = s.GetUniformLocation("u_MaxExposure");
    m_AutoExposureUniforms.speedUp = s.GetUniformLocation("u_SpeedUp");
    m_AutoExposureUniforms.speedDown = s.GetUniformLocation("u_SpeedDown");
    m_AutoExposureUniforms.targetLuminance = s.GetUniformLocation("u_TargetLuminance");
    m_AutoExposureUniforms.reset = s.GetUniformLocation("u_Reset");
}

void CompositePass::RefreshCompositeUniforms()
{
    if (!m_CompositeUniforms.shader)
        m_CompositeUniforms.shader = &ShaderManager::Get("Composite");

    Shader& s = *m_CompositeUniforms.shader;
    if (m_CompositeUniforms.programID == s.ID)
        return;

    m_CompositeUniforms.programID = s.ID;
    m_CompositeUniforms.autoExposure = s.GetUniformLocation("u_AutoExposure");
    m_CompositeUniforms.exposure = s.GetUniformLocation("exposure");
    m_CompositeUniforms.brightness = s.GetUniformLocation("brightness");
    m_CompositeUniforms.contrast = s.GetUniformLocation("contrast");
    m_CompositeUniforms.saturation = s.GetUniformLocation("saturation");
    m_CompositeUniforms.bloomIntensity = s.GetUniformLocation("bloomIntensity");
    m_CompositeUniforms.vignetteIntensity = s.GetUniformLocation("vignetteIntensity");
    m_CompositeUniforms.vignetteSmoothness = s.GetUniformLocation("vignetteSmoothness");
    m_CompositeUniforms.chromaticStrength = s.GetUniformLocation("chromaticStrength");
    m_CompositeUniforms.fogEnabled = s.GetUniformLocation("u_FogEnabled");
    m_CompositeUniforms.fogColor = s.GetUniformLocation("u_FogColor");
    m_CompositeUniforms.fogDensity = s.GetUniformLocation("u_FogDensity");
    m_CompositeUniforms.fogStart = s.GetUniformLocation("u_FogStart");
    m_CompositeUniforms.fogEnd = s.GetUniformLocation("u_FogEnd");
    m_CompositeUniforms.fogMode = s.GetUniformLocation("u_FogMode");
    m_CompositeUniforms.lensFlareEnabled = s.GetUniformLocation("u_LensFlareEnabled");
    m_CompositeUniforms.lutEnabled = s.GetUniformLocation("u_LUTEnabled");
    m_CompositeUniforms.lutIntensity = s.GetUniformLocation("u_LUTIntensity");
}

void CompositePass::RefreshFXAAUniforms()
{
    if (!m_FXAAUniforms.shader)
        m_FXAAUniforms.shader = &ShaderManager::Get("FXAA");

    Shader& s = *m_FXAAUniforms.shader;
    if (m_FXAAUniforms.programID == s.ID)
        return;

    m_FXAAUniforms.programID = s.ID;
    m_FXAAUniforms.fxaaEnabled = s.GetUniformLocation("u_FXAAEnabled");
    m_FXAAUniforms.texelSize = s.GetUniformLocation("u_TexelSize");
}

void CompositePass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = ctx.viewportWidth;
    desc.height = ctx.viewportHeight;
    desc.hasDepth = false;
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };

    m_Framebuffer = Framebuffer(desc);
    m_FXAAFramebuffer = Framebuffer(desc);

    if (m_AutoExposureSSBO == 0)
    {
        glCreateBuffers(1, &m_AutoExposureSSBO);
        struct {
            float exposure = 1.0f;
            float avgLuminance = 0.18f;
            float targetExposure = 1.0f;
            float padding = 0.0f;
        } initialData;
        glNamedBufferData(m_AutoExposureSSBO, sizeof(initialData), &initialData, GL_DYNAMIC_DRAW);
        RV_GPU_OBJECT_LABEL(GL_BUFFER, m_AutoExposureSSBO, "AutoExposureSSBO");
    }

    GLuint compTex = m_Framebuffer.GetColorAttachment(0);
    GLuint compFbo = m_Framebuffer.GetID();
    frame.registry.Register(RenderTargetID::CompositeTexture, { RenderResourceType::Texture, compTex });
    frame.registry.Register(RenderTargetID::FinalTexture, { RenderResourceType::Texture, compTex });
    frame.registry.Register(RenderTargetID::FinalFramebuffer, { RenderResourceType::Framebuffer, compFbo });

    m_RegisteredFinalTex = compTex;
    m_RegisteredFinalFBO = compFbo;
    m_FilteredFinalTex = 0;
    m_AppliedFilterMode = 0;
}

void CompositePass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_Framebuffer.GetWidth() == width && m_Framebuffer.GetHeight() == height)
        return;

    m_Framebuffer.Resize(width, height);
    m_FXAAFramebuffer.Resize(width, height);

    GLuint compTex = m_Framebuffer.GetColorAttachment(0);
    GLuint compFbo = m_Framebuffer.GetID();
    frame.registry.Register(RenderTargetID::CompositeTexture, { RenderResourceType::Texture, compTex });
    frame.registry.Register(RenderTargetID::FinalTexture, { RenderResourceType::Texture, compTex });
    frame.registry.Register(RenderTargetID::FinalFramebuffer, { RenderResourceType::Framebuffer, compFbo });

    m_RegisteredFinalTex = compTex;
    m_RegisteredFinalFBO = compFbo;
    m_FilteredFinalTex = 0;
    m_AppliedFilterMode = 0;
}

void CompositePass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (m_Framebuffer.GetWidth() != ctx.viewportWidth || m_Framebuffer.GetHeight() != ctx.viewportHeight)
    {
        OnResize(ctx.viewportWidth, ctx.viewportHeight, frame);
    }

    if (m_AutoExposureSSBO == 0)
    {
        glCreateBuffers(1, &m_AutoExposureSSBO);
        struct {
            float exposure = 1.0f;
            float avgLuminance = 0.18f;
            float targetExposure = 1.0f;
            float padding = 0.0f;
        } initialData;
        glNamedBufferData(m_AutoExposureSSBO, sizeof(initialData), &initialData, GL_DYNAMIC_DRAW);
        RV_GPU_OBJECT_LABEL(GL_BUFFER, m_AutoExposureSSBO, "AutoExposureSSBO");
    }

    auto& env = *ctx.environment;

    auto* mbRes = frame.registry.Get(RenderTargetID::MotionBlurTexture);
    GLuint i_ScreenTexture = (mbRes && mbRes->id != 0) ? mbRes->id : frame.registry.GetID(RenderTargetID::ScreenTexture);
    GLuint i_BloomBlurTexture = frame.registry.GetID(RenderTargetID::BloomTexture);
    auto* lfRes = frame.registry.Get(RenderTargetID::LensFlareTexture);
    GLuint i_LensFlareTexture = (lfRes && lfRes->id != 0) ? lfRes->id : 0;
    GLuint i_SsrTexture = frame.registry.GetID(RenderTargetID::SSRTexture);
    GLuint i_DepthTexture = frame.registry.GetID(RenderTargetID::DepthTexture);

    if (env.PostProcess_AutoExposure)
    {
        RefreshAutoExposureUniforms();
        Shader& autoExposureShader = *m_AutoExposureUniforms.shader;
        autoExposureShader.use();

        if (m_AutoExposureUniforms.deltaTime != -1)
            glUniform1f(m_AutoExposureUniforms.deltaTime, std::clamp(Time::GetDeltaTime(), 0.0001f, 0.1f));
        if (m_AutoExposureUniforms.minExposure != -1)
            glUniform1f(m_AutoExposureUniforms.minExposure, env.PostProcess_AutoExposureMin);
        if (m_AutoExposureUniforms.maxExposure != -1)
            glUniform1f(m_AutoExposureUniforms.maxExposure, env.PostProcess_AutoExposureMax);
        if (m_AutoExposureUniforms.speedUp != -1)
            glUniform1f(m_AutoExposureUniforms.speedUp, env.PostProcess_AutoExposureSpeedUp);
        if (m_AutoExposureUniforms.speedDown != -1)
            glUniform1f(m_AutoExposureUniforms.speedDown, env.PostProcess_AutoExposureSpeedDown);
        if (m_AutoExposureUniforms.targetLuminance != -1)
            glUniform1f(m_AutoExposureUniforms.targetLuminance, env.PostProcess_AutoExposureTarget);
        if (m_AutoExposureUniforms.reset != -1)
            glUniform1i(m_AutoExposureUniforms.reset, m_FirstFrame ? 1 : 0);
        m_FirstFrame = false;

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_AutoExposureSSBO);
        glBindSampler(0, 0);
        glBindTextureUnit(0, i_ScreenTexture);

        autoExposureShader.dispatch(1, 1, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }
    else
    {
        m_FirstFrame = true;
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    m_Framebuffer.BindViewport();

    RefreshCompositeUniforms();
    Shader& compositeShader = *m_CompositeUniforms.shader;
    compositeShader.use();

    if (m_CompositeUniforms.autoExposure != -1)
        glUniform1i(m_CompositeUniforms.autoExposure, env.PostProcess_AutoExposure ? 1 : 0);
    if (m_CompositeUniforms.exposure != -1)
        glUniform1f(m_CompositeUniforms.exposure, env.PostProcess_Exposure);
    if (m_CompositeUniforms.brightness != -1)
        glUniform1f(m_CompositeUniforms.brightness, env.PostProcess_Brightness);
    if (m_CompositeUniforms.contrast != -1)
        glUniform1f(m_CompositeUniforms.contrast, env.PostProcess_Contrast);
    if (m_CompositeUniforms.saturation != -1)
        glUniform1f(m_CompositeUniforms.saturation, env.PostProcess_Saturation);
    if (m_CompositeUniforms.bloomIntensity != -1)
        glUniform1f(m_CompositeUniforms.bloomIntensity, env.Bloom ? env.Bloom_Intensity : 0.0f);
    if (m_CompositeUniforms.vignetteIntensity != -1)
        glUniform1f(m_CompositeUniforms.vignetteIntensity, env.PostProcess_VignetteIntensity);
    if (m_CompositeUniforms.vignetteSmoothness != -1)
        glUniform1f(m_CompositeUniforms.vignetteSmoothness, env.PostProcess_VignetteSmoothness);
    if (m_CompositeUniforms.chromaticStrength != -1)
        glUniform1f(m_CompositeUniforms.chromaticStrength, env.PostProcess_ChromaticStrength);

    if (m_CompositeUniforms.fogEnabled != -1)
        glUniform1i(m_CompositeUniforms.fogEnabled, env.Fog_Enabled ? 1 : 0);
    if (m_CompositeUniforms.fogColor != -1)
        glUniform3f(m_CompositeUniforms.fogColor, env.Fog_Color.x, env.Fog_Color.y, env.Fog_Color.z);
    if (m_CompositeUniforms.fogDensity != -1)
        glUniform1f(m_CompositeUniforms.fogDensity, env.Fog_Density);
    if (m_CompositeUniforms.fogStart != -1)
        glUniform1f(m_CompositeUniforms.fogStart, env.Fog_Start);
    if (m_CompositeUniforms.fogEnd != -1)
        glUniform1f(m_CompositeUniforms.fogEnd, env.Fog_End);
    if (m_CompositeUniforms.fogMode != -1)
        glUniform1i(m_CompositeUniforms.fogMode, env.Fog_Mode);
    if (m_CompositeUniforms.lensFlareEnabled != -1)
        glUniform1i(m_CompositeUniforms.lensFlareEnabled, (env.LensFlare && i_LensFlareTexture != 0) ? 1 : 0);

    for (GLuint s = 0; s < 6; ++s)
        glBindSampler(s, 0);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_AutoExposureSSBO);

    glBindTextureUnit(0, i_ScreenTexture);
    glBindTextureUnit(1, i_BloomBlurTexture);
    glBindTextureUnit(2, i_SsrTexture);
    glBindTextureUnit(3, i_DepthTexture);

    bool useLUT = env.PostProcess_LUTEnabled && env.PostProcess_LUTUUID.IsValid();
    GLuint lutTexID = 0;
    if (useLUT)
    {
        auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(env.PostProcess_LUTUUID);
        if (texAsset && texAsset->IsValid())
        {
            auto& tex = TextureCache::Get().GetOrCreate(texAsset);
            lutTexID = tex.GetID();
            if (lutTexID != 0 && lutTexID != m_ConfiguredLUTTexID)
            {
                glTextureParameteri(lutTexID, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTextureParameteri(lutTexID, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTextureParameteri(lutTexID, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTextureParameteri(lutTexID, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                m_ConfiguredLUTTexID = lutTexID;
            }
        }
        else
        {
            useLUT = false;
        }
    }

    if (m_CompositeUniforms.lutEnabled != -1)
        glUniform1i(m_CompositeUniforms.lutEnabled, useLUT ? 1 : 0);
    if (m_CompositeUniforms.lutIntensity != -1)
        glUniform1f(m_CompositeUniforms.lutIntensity, env.PostProcess_LUTIntensity);

    if (lutTexID == 0)
        lutTexID = TextureCache::Get().GetWhiteTexture().GetID();
    glBindTextureUnit(4, lutTexID);
    glBindTextureUnit(5, i_LensFlareTexture);

    Renderer::DrawFullScreenQuad();

    bool useFXAA = false;
    GLenum filterMode = GL_NEAREST;
    if (ProjectManager::IsProjectLoaded())
    {
        const auto& settings = ProjectManager::GetActiveProject()->GetSettings();
        useFXAA = settings.fxaaEnabled;
        filterMode = (settings.scalingFilter == ScalingFilter::Linear) ? GL_LINEAR : GL_NEAREST;
    }

    GLuint finalTex = m_Framebuffer.GetColorAttachment(0);
    GLuint finalFBO = m_Framebuffer.GetID();

    if (useFXAA)
    {
        m_FXAAFramebuffer.BindViewport();

        RefreshFXAAUniforms();
        Shader& fxaaShader = *m_FXAAUniforms.shader;
        fxaaShader.use();

        if (m_FXAAUniforms.fxaaEnabled != -1)
            glUniform1i(m_FXAAUniforms.fxaaEnabled, 1);
        if (m_FXAAUniforms.texelSize != -1)
            glUniform2f(m_FXAAUniforms.texelSize, 1.0f / static_cast<float>(ctx.viewportWidth), 1.0f / static_cast<float>(ctx.viewportHeight));

        glBindTextureUnit(0, finalTex);
        Renderer::DrawFullScreenQuad();

        finalTex = m_FXAAFramebuffer.GetColorAttachment(0);
        finalFBO = m_FXAAFramebuffer.GetID();
    }

    if (finalTex != m_RegisteredFinalTex)
    {
        frame.registry.Register(RenderTargetID::FinalTexture, { RenderResourceType::Texture, finalTex });
        m_RegisteredFinalTex = finalTex;
    }
    if (finalFBO != m_RegisteredFinalFBO)
    {
        frame.registry.Register(RenderTargetID::FinalFramebuffer, { RenderResourceType::Framebuffer, finalFBO });
        m_RegisteredFinalFBO = finalFBO;
    }

    if (finalTex != m_FilteredFinalTex || filterMode != m_AppliedFilterMode)
    {
        glTextureParameteri(finalTex, GL_TEXTURE_MIN_FILTER, filterMode);
        glTextureParameteri(finalTex, GL_TEXTURE_MAG_FILTER, filterMode);
        m_FilteredFinalTex = finalTex;
        m_AppliedFilterMode = filterMode;
    }

    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
