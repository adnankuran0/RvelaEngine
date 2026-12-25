#include "rvelapch.h"
#include "Renderer/GPUResourceManager.h"
#include "LensFlarePass.h"
#include "Core/Time.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Camera.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TextureAsset.h"
#include "Scene/Environment.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace rv;

namespace {

float SmoothStep(float edge0, float edge1, float x)
{
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}

LensFlarePass::~LensFlarePass()
{
    if (m_LightSSBO != 0)
    {
        glDeleteBuffers(1, &m_LightSSBO);
        m_LightSSBO = 0;
    }
    if (m_VisibilitySSBO != 0)
    {
        glDeleteBuffers(1, &m_VisibilitySSBO);
        m_VisibilitySSBO = 0;
    }
}

void LensFlarePass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = std::max(1u, ctx.viewportWidth / 2);
    desc.height = std::max(1u, ctx.viewportHeight / 2);
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGB16F, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
    };
    desc.hasDepth = false;

    m_Framebuffer = Framebuffer(desc);
    frame.registry.Register(RenderTargetID::LensFlareTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });

    m_SlotLightIDs.fill(UINT32_MAX);

    glCreateBuffers(1, &m_LightSSBO);
    glNamedBufferData(m_LightSSBO, MaxFlareLights * sizeof(FlareLightGPU), nullptr, GL_DYNAMIC_DRAW);

    std::array<FlareVisibilityGPU, MaxVisibilitySlots> initVis{};
    for (auto& v : initVis)
    {
        v.lightID = UINT32_MAX;
        v.visibility = 0.0f;
    }
    glCreateBuffers(1, &m_VisibilitySSBO);
    glNamedBufferData(m_VisibilitySSBO, MaxVisibilitySlots * sizeof(FlareVisibilityGPU), initVis.data(), GL_DYNAMIC_DRAW);
}

void LensFlarePass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    uint32_t targetWidth = std::max(1u, width / 2);
    uint32_t targetHeight = std::max(1u, height / 2);
    if (m_Framebuffer.GetWidth() == targetWidth && m_Framebuffer.GetHeight() == targetHeight)
        return;

    m_Framebuffer.Resize(targetWidth, targetHeight);
    frame.registry.Register(RenderTargetID::LensFlareTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}

uint32_t LensFlarePass::GetOrAllocateSlot(uint32_t lightID)
{
    for (uint32_t i = 0; i < MaxVisibilitySlots; ++i)
    {
        if (m_SlotLightIDs[i] == lightID)
            return i;
    }
    for (uint32_t i = 0; i < MaxVisibilitySlots; ++i)
    {
        if (m_SlotLightIDs[i] == UINT32_MAX)
        {
            m_SlotLightIDs[i] = lightID;
            return i;
        }
    }
    uint32_t evicted = m_NextEvictSlot;
    m_NextEvictSlot = (m_NextEvictSlot + 1) % MaxVisibilitySlots;
    m_SlotLightIDs[evicted] = lightID;
    return evicted;
}

void LensFlarePass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    uint32_t targetWidth = std::max(1u, ctx.viewportWidth / 2);
    uint32_t targetHeight = std::max(1u, ctx.viewportHeight / 2);
    if (m_Framebuffer.GetWidth() != targetWidth || m_Framebuffer.GetHeight() != targetHeight)
    {
        OnResize(ctx.viewportWidth, ctx.viewportHeight, frame);
    }

    auto& env = *ctx.environment;
    if (!env.LensFlare || !ctx.camera)
    {
        m_Framebuffer.BindViewport();
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        Framebuffer::BindDefault();
        return;
    }

    const glm::mat4 view = ctx.camera->GetViewMatrix();
    const glm::mat4 proj = ctx.camera->GetProjectionMatrix();
    const glm::mat4 viewProj = proj * view;
    const glm::vec3 camPos = ctx.camera->Position;
    const float aspectRatio = ctx.camera->GetAspectRatio();

    std::vector<FlareLightGPU> flareLights;
    flareLights.reserve(MaxFlareLights);

    auto tryAddLight = [&](const glm::vec3& worldPos, const glm::vec3& color, float scale, uint32_t lightID, bool isDirectional)
    {
        if (flareLights.size() >= MaxFlareLights)
            return;

        glm::vec4 clip = viewProj * glm::vec4(worldPos, 1.0f);
        if (clip.w <= 0.0001f)
            return;

        glm::vec3 ndc = glm::vec3(clip) / clip.w;
        glm::vec2 uv = glm::vec2(ndc.x, ndc.y) * 0.5f + 0.5f;

        float maxAxisDist = std::max(std::abs(uv.x - 0.5f), std::abs(uv.y - 0.5f));
        float edgeFade = 1.0f - SmoothStep(0.45f, 0.72f, maxAxisDist);
        if (edgeFade <= 0.001f)
            return;

        FlareLightGPU gpu{};
        gpu.uv = uv;
        gpu.depth = isDirectional ? 0.99998f : (ndc.z * 0.5f + 0.5f);
        gpu.scale = scale;
        gpu.color = color;
        gpu.lightID = lightID;
        gpu.edgeFade = edgeFade;
        gpu.isDirectional = isDirectional ? 1.0f : 0.0f;
        gpu.slotIndex = GetOrAllocateSlot(lightID);
        flareLights.push_back(gpu);
    };

    if (ctx.directionalLight.has_value())
    {
        const auto& dl = ctx.directionalLight.value();
        if (dl.lensFlare && dl.lensFlareIntensity > 0.001f && dl.intensity > 0.001f)
        {
            glm::vec3 sunDir = -glm::normalize(dl.direction);
            glm::vec3 worldPos = camPos + sunDir * 500.0f;
            glm::vec3 flareColor = dl.color * std::min(dl.intensity, 10.0f) * 0.25f * dl.lensFlareIntensity;
            tryAddLight(worldPos, flareColor, dl.lensFlareScale, dl.lightID, true);
        }
    }

    for (const auto& pl : ctx.pointLights)
    {
        if (!pl.lensFlare || pl.lensFlareIntensity <= 0.001f || pl.intensity <= 0.001f)
            continue;

        float dist = glm::length(pl.position - camPos);
        float atten = 1.0f / (1.0f + 0.015f * dist * dist);
        glm::vec3 flareColor = pl.color * pl.intensity * 0.08f * atten * pl.lensFlareIntensity;
        if (glm::dot(flareColor, glm::vec3(1.0f)) <= 0.001f)
            continue;

        tryAddLight(pl.position, flareColor, pl.lensFlareScale, pl.lightID, false);
    }

    for (const auto& sl : ctx.spotLights)
    {
        if (!sl.lensFlare || sl.lensFlareIntensity <= 0.001f || sl.intensity <= 0.001f)
            continue;

        glm::vec3 toCam = camPos - sl.position;
        float dist = glm::length(toCam);
        if (dist <= 0.0001f)
            continue;

        float cosAngle = glm::dot(toCam / dist, glm::normalize(sl.direction));
        float coneFactor = SmoothStep(sl.outerCutoff, sl.innerCutoff, cosAngle);
        if (coneFactor <= 0.001f)
            continue;

        float atten = 1.0f / (1.0f + 0.015f * dist * dist);
        glm::vec3 flareColor = sl.color * sl.intensity * 0.1f * atten * coneFactor * sl.lensFlareIntensity;
        tryAddLight(sl.position, flareColor, sl.lensFlareScale, sl.lightID, false);
    }

    if (flareLights.empty())
    {
        m_Framebuffer.BindViewport();
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        Framebuffer::BindDefault();
        return;
    }

    const uint32_t lightCount = static_cast<uint32_t>(flareLights.size());
    glNamedBufferSubData(m_LightSSBO, 0, lightCount * sizeof(FlareLightGPU), flareLights.data());

    auto* depthRes = frame.registry.Get(RenderTargetID::DepthTexture);
    GLuint depthTexID = depthRes ? depthRes->id : 0;

    // Occlusion compute pass
    Shader& occShader = ShaderManager::Get("LensFlareOcclusion");
    occShader.use();
    occShader.setInt("u_DepthTexture", 0);
    occShader.setUInt("u_LightCount", lightCount);
    occShader.setFloat("u_DeltaTime", std::clamp(Time::GetDeltaTime(), 0.0001f, 0.1f));
    occShader.setFloat("u_FadeSpeed", env.LensFlare_FadeSpeed);
    occShader.setFloat("u_AspectRatio", aspectRatio);

    glBindSampler(0, 0);
    glBindTextureUnit(0, depthTexID);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_LightSSBO);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_VisibilitySSBO);

    occShader.dispatch(lightCount, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    // Procedural flare render pass
    glDisable(GL_DEPTH_TEST);
    m_Framebuffer.BindViewport();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    Shader& flareShader = ShaderManager::Get("LensFlare");
    flareShader.use();
    flareShader.setUInt("u_LightCount", lightCount);
    flareShader.setFloat("u_AspectRatio", aspectRatio);
    flareShader.setFloat("u_Intensity", env.LensFlare_Intensity);
    flareShader.setFloat("u_StarburstIntensity", env.LensFlare_StarburstIntensity);
    flareShader.setFloat("u_GhostIntensity", env.LensFlare_GhostIntensity);
    flareShader.setInt("u_GhostCount", env.LensFlare_GhostCount);
    flareShader.setFloat("u_GhostSpacing", env.LensFlare_GhostSpacing);
    flareShader.setFloat("u_HaloIntensity", env.LensFlare_HaloIntensity);
    flareShader.setFloat("u_HaloRadius", env.LensFlare_HaloRadius);
    flareShader.setFloat("u_AnamorphicIntensity", env.LensFlare_AnamorphicIntensity);
    flareShader.setFloat("u_ChromaticDispersion", env.LensFlare_ChromaticDispersion);

    bool useDirt = env.LensFlare_DirtEnabled && env.LensFlare_DirtUUID.IsValid();
    GLuint dirtTexID = 0;
    if (useDirt)
    {
        auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(env.LensFlare_DirtUUID);
        if (texAsset && texAsset->IsValid())
        {
            auto& tex = Renderer::GetResourceManager().GetOrUploadTexture(texAsset);
            dirtTexID = tex.GetID();
        }
        else
        {
            useDirt = false;
        }
    }

    flareShader.setBool("u_DirtEnabled", useDirt);
    flareShader.setFloat("u_DirtIntensity", env.LensFlare_DirtIntensity);
    flareShader.setInt("u_DirtTexture", 0);
    glBindTextureUnit(0, useDirt ? dirtTexID : 0);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_LightSSBO);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_VisibilitySSBO);

    Renderer::DrawFullScreenQuad();

    glBindTextureUnit(0, 0);
    glEnable(GL_DEPTH_TEST);
    Framebuffer::BindDefault();
}
