#include "rvelapch.h"
#include "CompositePass.h"
#include "Core/Time.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Scene/Environment.h"
#include "Renderer/Renderer.h"
#include "Renderer/TextureCache.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TextureAsset.h"
#include "Utils/ProjectManager.h"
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
    }

    frame.registry.Register("CompositeTexture", { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
    frame.registry.Register("FinalTexture", { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
    frame.registry.Register("FinalFramebuffer", { RenderResourceType::Framebuffer, m_Framebuffer.GetID() });
}

void CompositePass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_Framebuffer.GetWidth() == width && m_Framebuffer.GetHeight() == height)
        return;

    m_Framebuffer.Resize(width, height);
    m_FXAAFramebuffer.Resize(width, height);

    frame.registry.Register("CompositeTexture", { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
    frame.registry.Register("FinalTexture", { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
    frame.registry.Register("FinalFramebuffer", { RenderResourceType::Framebuffer, m_Framebuffer.GetID() });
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
    }

    auto& env = *ctx.environment;

    auto* mbRes = frame.registry.Get("MotionBlurTexture");
    auto i_ScreenTexture = (mbRes && mbRes->id != 0) ? mbRes->id : frame.registry.Get("ScreenTexture")->id;
    auto i_BloomBlurTexture = frame.registry.Get("BloomTexture")->id;
    auto* lfRes = frame.registry.Get("LensFlareTexture");
    auto i_LensFlareTexture = (lfRes && lfRes->id != 0) ? lfRes->id : 0;
    auto i_SsrTexture = frame.registry.Get("SSRTexture")->id;

    auto i_DepthTexture = frame.registry.Get("DepthTexture")->id;

    if (env.PostProcess_AutoExposure)
    {
        Shader& autoExposureShader = ShaderManager::Get("AutoExposure");
        autoExposureShader.use();
        autoExposureShader.setFloat("u_DeltaTime", std::clamp(Time::GetDeltaTime(), 0.0001f, 0.1f));
        autoExposureShader.setFloat("u_MinExposure", env.PostProcess_AutoExposureMin);
        autoExposureShader.setFloat("u_MaxExposure", env.PostProcess_AutoExposureMax);
        autoExposureShader.setFloat("u_SpeedUp", env.PostProcess_AutoExposureSpeedUp);
        autoExposureShader.setFloat("u_SpeedDown", env.PostProcess_AutoExposureSpeedDown);
        autoExposureShader.setFloat("u_TargetLuminance", env.PostProcess_AutoExposureTarget);
        autoExposureShader.setBool("u_Reset", m_FirstFrame);
        m_FirstFrame = false;

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_AutoExposureSSBO);
        glBindTextureUnit(0, i_ScreenTexture);

        autoExposureShader.dispatch(1, 1, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

        glBindTextureUnit(0, 0);
    }
    else
    {
        m_FirstFrame = true;
    }

    glDisable(GL_DEPTH_TEST);

    m_Framebuffer.BindViewport();
    glClear(GL_COLOR_BUFFER_BIT);

    Shader& compositeShader = ShaderManager::Get("Composite");
    compositeShader.use();
    compositeShader.setBool("u_AutoExposure", env.PostProcess_AutoExposure);
    compositeShader.setFloat("exposure", env.PostProcess_Exposure);
    compositeShader.setFloat("brightness", env.PostProcess_Brightness);
    compositeShader.setFloat("contrast", env.PostProcess_Contrast);
    compositeShader.setFloat("saturation", env.PostProcess_Saturation);
    compositeShader.setFloat("bloomIntensity", env.Bloom ? env.Bloom_Intensity : 0.0f);
    compositeShader.setFloat("vignetteIntensity", env.PostProcess_VignetteIntensity);
    compositeShader.setFloat("vignetteSmoothness", env.PostProcess_VignetteSmoothness);
    compositeShader.setFloat("chromaticStrength", env.PostProcess_ChromaticStrength);

    compositeShader.setBool("u_FogEnabled", env.Fog_Enabled);
    compositeShader.setVec3("u_FogColor", env.Fog_Color);
    compositeShader.setFloat("u_FogDensity", env.Fog_Density);
    compositeShader.setFloat("u_FogStart", env.Fog_Start);
    compositeShader.setFloat("u_FogEnd", env.Fog_End);
    compositeShader.setInt("u_FogMode", env.Fog_Mode);

    compositeShader.setInt("screenTexture", 0);
    compositeShader.setInt("bloomTexture", 1);
    compositeShader.setInt("ssrTexture", 2);
    compositeShader.setInt("depthTexture", 3);
    compositeShader.setInt("lutTexture", 4);
    compositeShader.setInt("lensFlareTexture", 5);
    compositeShader.setBool("u_LensFlareEnabled", env.LensFlare && i_LensFlareTexture != 0);

    for (int s = 0; s < 6; ++s)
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
            glTextureParameteri(lutTexID, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(lutTexID, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTextureParameteri(lutTexID, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(lutTexID, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
        else
        {
            useLUT = false;
        }
    }
    compositeShader.setBool("u_LUTEnabled", useLUT);
    compositeShader.setFloat("u_LUTIntensity", env.PostProcess_LUTIntensity);

    if (lutTexID == 0)
        lutTexID = TextureCache::Get().GetWhiteTexture().GetID();
    glBindTextureUnit(4, lutTexID);
    glBindTextureUnit(5, i_LensFlareTexture);

    Renderer::DrawFullScreenQuad();

    for (int s = 0; s < 6; ++s)
        glBindTextureUnit(s, 0);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);

    bool useFXAA = false;
    if (ProjectManager::IsProjectLoaded())
    {
        useFXAA = ProjectManager::GetActiveProject()->GetSettings().fxaaEnabled;
    }

    if (useFXAA)
    {
        m_FXAAFramebuffer.BindViewport();
        glClear(GL_COLOR_BUFFER_BIT);

        Shader& fxaaShader = ShaderManager::Get("FXAA");
        fxaaShader.use();
        fxaaShader.setInt("u_Texture", 0);
        fxaaShader.setBool("u_FXAAEnabled", true);
        fxaaShader.setVec2("u_TexelSize", glm::vec2(1.0f / ctx.viewportWidth, 1.0f / ctx.viewportHeight));

        glBindTextureUnit(0, m_Framebuffer.GetColorAttachment(0));
        Renderer::DrawFullScreenQuad();

        frame.registry.Register("FinalTexture", { RenderResourceType::Texture, m_FXAAFramebuffer.GetColorAttachment(0) });
        frame.registry.Register("FinalFramebuffer", { RenderResourceType::Framebuffer, m_FXAAFramebuffer.GetID() });
    }
    else
    {
        frame.registry.Register("FinalTexture", { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
        frame.registry.Register("FinalFramebuffer", { RenderResourceType::Framebuffer, m_Framebuffer.GetID() });
    }

    GLuint finalTex = useFXAA ? m_FXAAFramebuffer.GetColorAttachment(0) : m_Framebuffer.GetColorAttachment(0);
    GLenum filterMode = GL_NEAREST;
    if (ProjectManager::IsProjectLoaded())
    {
        if (ProjectManager::GetActiveProject()->GetSettings().scalingFilter == ScalingFilter::Linear)
            filterMode = GL_LINEAR;
        else
            filterMode = GL_NEAREST;
    }
    glTextureParameteri(finalTex, GL_TEXTURE_MIN_FILTER, filterMode);
    glTextureParameteri(finalTex, GL_TEXTURE_MAG_FILTER, filterMode);

    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
