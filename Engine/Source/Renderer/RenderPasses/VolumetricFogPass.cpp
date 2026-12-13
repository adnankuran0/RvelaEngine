#include "rvelapch.h"
#include "VolumetricFogPass.h"
#include "Renderer/Camera.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include "Scene/Environment.h"
#include "Core/ProjectManager.h"

using namespace rv;

VolumetricFogPass::~VolumetricFogPass()
{
    DestroyVolumeTextures();
}

void VolumetricFogPass::CreateVolumeTextures(int x, int y, int z)
{
    DestroyVolumeTextures();

    m_GridX = x;
    m_GridY = y;
    m_GridZ = z;

    GLuint textures[3] = { 0, 0, 0 };
    glCreateTextures(GL_TEXTURE_3D, 3, textures);
    m_ScatteringVolume[0] = textures[0];
    m_ScatteringVolume[1] = textures[1];
    m_IntegratedVolume = textures[2];

    for (GLuint tex : textures)
    {
        glTextureStorage3D(tex, 1, GL_RGBA16F, x, y, z);
        glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    }

    m_HistoryValid = false;
}

void VolumetricFogPass::DestroyVolumeTextures()
{
    if (m_ScatteringVolume[0] != 0 || m_ScatteringVolume[1] != 0)
    {
        glDeleteTextures(2, m_ScatteringVolume);
        m_ScatteringVolume[0] = 0;
        m_ScatteringVolume[1] = 0;
    }

    if (m_IntegratedVolume != 0)
    {
        glDeleteTextures(1, &m_IntegratedVolume);
        m_IntegratedVolume = 0;
    }

    m_GridX = 0;
    m_GridY = 0;
    m_GridZ = 0;
    m_HistoryValid = false;
}

void VolumetricFogPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    bool halfRes = true;
    int stepCount = 24;

    if (ProjectManager::IsProjectLoaded())
    {
        const auto& s = ProjectManager::GetActiveProject()->GetSettings();
        halfRes = s.volumetricFogHalfResolution;
        stepCount = s.volumetricFogSteps;
    }
    else if (ctx.environment)
    {
        halfRes = ctx.environment->VolumetricFog_HalfResolution;
        stepCount = ctx.environment->VolumetricFog_Steps;
    }

    int gridX = halfRes ? 160 : 240;
    int gridY = halfRes ? 90 : 135;
    int gridZ = std::clamp(stepCount * 2, 32, 128);

    CreateVolumeTextures(gridX, gridY, gridZ);
    frame.registry.Register(RenderTargetID::VolumetricFogTexture, { RenderResourceType::Texture, m_IntegratedVolume });
}

void VolumetricFogPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    (void)width;
    (void)height;
    (void)frame;
}

void VolumetricFogPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!ctx.environment || !ctx.environment->VolumetricFog)
    {
        m_HistoryValid = false;
        return;
    }

    bool halfRes = ctx.environment->VolumetricFog_HalfResolution;
    int stepCount = ctx.environment->VolumetricFog_Steps;
    if (ProjectManager::IsProjectLoaded())
    {
        const auto& s = ProjectManager::GetActiveProject()->GetSettings();
        halfRes = s.volumetricFogHalfResolution;
        stepCount = s.volumetricFogSteps;
    }

    int targetX = halfRes ? 160 : 240;
    int targetY = halfRes ? 90 : 135;
    int targetZ = std::clamp(stepCount * 2, 32, 128);

    if (targetX != m_GridX || targetY != m_GridY || targetZ != m_GridZ)
    {
        CreateVolumeTextures(targetX, targetY, targetZ);
        frame.registry.Register(RenderTargetID::VolumetricFogTexture, { RenderResourceType::Texture, m_IntegratedVolume });
    }

    auto* depthRes = frame.registry.Get(RenderTargetID::DepthTexture);
    auto* dirShadowRes = frame.registry.Get(RenderTargetID::DirectionalShadowMap);
    auto* pointShadowRes = frame.registry.Get(RenderTargetID::PointShadowMap);
    auto* spotShadowRes = frame.registry.Get(RenderTargetID::SpotShadowMap);
    auto* screenBufferRes = frame.registry.Get(RenderTargetID::ScreenBuffer);
    auto* intermediateBufferRes = frame.registry.Get(RenderTargetID::IntermediateBuffer);

    if (!depthRes || !screenBufferRes || !intermediateBufferRes)
        return;

    GLuint i_Depth = depthRes->id;
    GLuint screenFBO = screenBufferRes->id;
    GLuint intermediateFBO = intermediateBufferRes->id;

    const auto& env = *ctx.environment;
    float fogNear = std::max(ctx.camera ? ctx.camera->NearClip : 0.1f, 0.1f);
    float fogFar = std::max(env.VolumetricFog_MaxDistance, fogNear + 1.0f);

    if (ctx.camera && !ctx.camera->prevViewProjValid)
        m_HistoryValid = false;

    int prevIdx = m_HistoryIndex;
    int currIdx = 1 - m_HistoryIndex;

    Shader& injectShader = ShaderManager::Get("VolumetricFogInject");
    injectShader.use();

    glBindImageTexture(0, m_ScatteringVolume[currIdx], 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindTextureUnit(0, m_ScatteringVolume[prevIdx]);
    glBindTextureUnit(1, dirShadowRes ? dirShadowRes->id : 0);
    glBindTextureUnit(2, pointShadowRes ? pointShadowRes->id : 0);
    glBindTextureUnit(3, spotShadowRes ? spotShadowRes->id : 0);

    glUniform3i(injectShader.GetUniformLocation("u_GridSize"), m_GridX, m_GridY, m_GridZ);
    injectShader.setFloat("u_FogNear", fogNear);
    injectShader.setFloat("u_FogFar", fogFar);
    injectShader.setFloat("u_FogDensity", env.VolumetricFog_Density);
    injectShader.setFloat("u_Extinction", env.VolumetricFog_Extinction);
    injectShader.setFloat("u_Anisotropy", env.VolumetricFog_Anisotropy);
    injectShader.setFloat("u_HeightFalloff", env.VolumetricFog_HeightFalloff);
    injectShader.setFloat("u_BaseHeight", env.VolumetricFog_BaseHeight);
    injectShader.setFloat("u_AmbientIntensity", env.VolumetricFog_AmbientIntensity);
    injectShader.setVec3("u_FogColor", env.VolumetricFog_Color);
    injectShader.setMat4("u_PrevView", m_PrevView);
    injectShader.setMat4("u_PrevViewProj", m_PrevViewProj);
    injectShader.setBool("u_HistoryValid", m_HistoryValid);
    injectShader.setFloat("u_TemporalBlend", 0.90f);
    injectShader.setUInt("u_FrameIndex", m_FrameIndex);

    injectShader.dispatch(static_cast<unsigned int>((m_GridX + 7) / 8),
                          static_cast<unsigned int>((m_GridY + 7) / 8),
                          static_cast<unsigned int>(m_GridZ));
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindTextureUnit(0, 0);
    glBindTextureUnit(1, 0);
    glBindTextureUnit(2, 0);
    glBindTextureUnit(3, 0);

    Shader& integrateShader = ShaderManager::Get("VolumetricFogIntegrate");
    integrateShader.use();

    glBindTextureUnit(0, m_ScatteringVolume[currIdx]);
    glBindImageTexture(0, m_IntegratedVolume, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    glUniform3i(integrateShader.GetUniformLocation("u_GridSize"), m_GridX, m_GridY, m_GridZ);
    integrateShader.setFloat("u_FogNear", fogNear);
    integrateShader.setFloat("u_FogFar", fogFar);
    integrateShader.setFloat("u_Intensity", env.VolumetricFog_Intensity);

    integrateShader.dispatch(static_cast<unsigned int>((m_GridX + 7) / 8),
                             static_cast<unsigned int>((m_GridY + 7) / 8),
                             1u);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);

    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindTextureUnit(0, 0);

    // Pass 3: Screen blend using 3D integrated froxel lookup
    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    Shader& blendShader = ShaderManager::Get("VolumetricFogBlend");
    blendShader.use();

    glBindTextureUnit(0, m_IntegratedVolume);
    glBindTextureUnit(1, i_Depth);

    blendShader.setInt("u_IntegratedFog", 0);
    blendShader.setInt("gDepth", 1);
    blendShader.setFloat("u_FogNear", fogNear);
    blendShader.setFloat("u_FogFar", fogFar);

    Renderer::DrawFullScreenQuad();

    glBindTextureUnit(0, 0);
    glBindTextureUnit(1, 0);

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

    if (ctx.camera)
    {
        m_PrevView = ctx.camera->GetViewMatrix();
        m_PrevViewProj = ctx.camera->GetProjectionMatrix() * m_PrevView;
        m_HistoryValid = true;
    }

    m_HistoryIndex = currIdx;
    m_FrameIndex++;

    frame.registry.Register(RenderTargetID::VolumetricFogTexture, { RenderResourceType::Texture, m_IntegratedVolume });
}
