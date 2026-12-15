#include "rvelapch.h"
#include "DecalPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/Camera.h"
#include "Renderer/ReflectionProbeManager.h"
#include "Scene/Environment.h"
#include <algorithm>

namespace rv {

DecalPass::~DecalPass()
{
    if (m_CubeVAO != 0)
    {
        glDeleteVertexArrays(1, &m_CubeVAO);
        m_CubeVAO = 0;
    }
    if (m_CubeVBO != 0)
    {
        glDeleteBuffers(1, &m_CubeVBO);
        m_CubeVBO = 0;
    }
    if (m_InstanceSSBO != 0)
    {
        glDeleteBuffers(1, &m_InstanceSSBO);
        m_InstanceSSBO = 0;
    }
}

void DecalPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    static const float cubeVertices[] = {
        // Back
        -0.5f, -0.5f, -0.5f,
         0.5f,  0.5f, -0.5f,
         0.5f, -0.5f, -0.5f,
         0.5f,  0.5f, -0.5f,
        -0.5f, -0.5f, -0.5f,
        -0.5f,  0.5f, -0.5f,

        // Front
        -0.5f, -0.5f,  0.5f,
         0.5f, -0.5f,  0.5f,
         0.5f,  0.5f,  0.5f,
         0.5f,  0.5f,  0.5f,
        -0.5f,  0.5f,  0.5f,
        -0.5f, -0.5f,  0.5f,

        // Left
        -0.5f,  0.5f,  0.5f,
        -0.5f,  0.5f, -0.5f,
        -0.5f, -0.5f, -0.5f,
        -0.5f, -0.5f, -0.5f,
        -0.5f, -0.5f,  0.5f,
        -0.5f,  0.5f,  0.5f,

        // Right
         0.5f,  0.5f,  0.5f,
         0.5f, -0.5f, -0.5f,
         0.5f,  0.5f, -0.5f,
         0.5f, -0.5f, -0.5f,
         0.5f,  0.5f,  0.5f,
         0.5f, -0.5f,  0.5f,

        // Bottom
        -0.5f, -0.5f, -0.5f,
         0.5f, -0.5f, -0.5f,
         0.5f, -0.5f,  0.5f,
         0.5f, -0.5f,  0.5f,
        -0.5f, -0.5f,  0.5f,
        -0.5f, -0.5f, -0.5f,

        // Top
        -0.5f,  0.5f, -0.5f,
         0.5f,  0.5f,  0.5f,
         0.5f,  0.5f, -0.5f,
         0.5f,  0.5f,  0.5f,
        -0.5f,  0.5f, -0.5f,
        -0.5f,  0.5f,  0.5f
    };

    glGenVertexArrays(1, &m_CubeVAO);
    glGenBuffers(1, &m_CubeVBO);

    glBindVertexArray(m_CubeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_CubeVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVertices), cubeVertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glGenBuffers(1, &m_InstanceSSBO);
    m_SSBOCapacity = 64;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_InstanceSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER, m_SSBOCapacity * sizeof(DecalInstanceData), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void DecalPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (frame.decalCommands.empty())
        return;

    auto* screenRes = frame.registry.Get(RenderTargetID::ScreenBuffer);
    auto* depthRes = frame.registry.Get(RenderTargetID::DepthTexture);
    auto* normalRes = frame.registry.Get(RenderTargetID::NormalTexture);

    if (!screenRes || !depthRes || !normalRes)
        return;

    m_InstanceData.clear();
    m_Batches.clear();

    bool anyLit = false;
    bool anyShadows = false;

    for (const auto& cmd : frame.decalCommands)
    {
        if (cmd.distanceFade)
        {
            float maxDistSq = cmd.fadeEnd * cmd.fadeEnd;
            if (cmd.distanceToCamera > maxDistSq)
                continue;
        }

        if (cmd.lit)
        {
            anyLit = true;
            if (cmd.receiveShadows)
                anyShadows = true;
        }

        const GLuint texID = (cmd.hasTexture && cmd.textureID != 0) ? cmd.textureID : 0;
        const GLuint normalTexID = (cmd.hasNormalMap && cmd.normalTextureID != 0) ? cmd.normalTextureID : 0;
        const GLuint roughnessTexID = (cmd.hasRoughnessMap && cmd.roughnessTextureID != 0) ? cmd.roughnessTextureID : 0;

        DecalInstanceData inst;
        inst.model = cmd.worldMatrix;
        inst.invModel = cmd.invWorldMatrix;
        inst.color = cmd.color;
        inst.params0 = glm::vec4(cmd.opacity, cmd.angleCutoff, cmd.upperFade, cmd.lowerFade);
        inst.params1 = glm::vec4(cmd.fadeStart, cmd.fadeEnd, cmd.roughness, cmd.metallic);
        inst.params2 = glm::vec4(
            cmd.normalStrength,
            normalTexID != 0 ? 1.0f : 0.0f,
            roughnessTexID != 0 ? 1.0f : 0.0f,
            0.0f
        );
        inst.flags = glm::vec4(
            texID != 0 ? 1.0f : 0.0f,
            cmd.lit ? 1.0f : 0.0f,
            cmd.receiveShadows ? 1.0f : 0.0f,
            cmd.distanceFade ? 1.0f : 0.0f
        );

        const uint32_t idx = static_cast<uint32_t>(m_InstanceData.size());
        m_InstanceData.push_back(inst);

        if (!m_Batches.empty()
            && m_Batches.back().textureID == texID
            && m_Batches.back().normalTextureID == normalTexID
            && m_Batches.back().roughnessTextureID == roughnessTexID
            && m_Batches.back().samplerID == cmd.samplerID)
        {
            m_Batches.back().count++;
        }
        else
        {
            m_Batches.push_back(DecalBatch{ texID, normalTexID, roughnessTexID, cmd.samplerID, idx, 1 });
        }
    }

    if (m_InstanceData.empty())
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, screenRes->id);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    frame.stateCache.SetBlend(true, BlendMode::Mix);
    frame.stateCache.SetDepthTest(false);
    frame.stateCache.SetDepthWrite(false);
    frame.stateCache.SetCullMode(CullMode::Front);

    Shader& shader = ShaderManager::Get("Decal");
    shader.use();

    glBindTextureUnit(0, depthRes->id);
    glBindTextureUnit(1, normalRes->id);

    constexpr int DIR_SHADOW_MAP_SLOT = 6;
    constexpr int POINT_SHADOW_MAP_SLOT = 7;
    constexpr int IRRADIANCE_MAP_SLOT = 8;
    constexpr int PREFILTER_MAP_SLOT = 9;
    constexpr int BRDF_LUT_SLOT = 10;
    constexpr int SPOT_SHADOW_MAP_SLOT = 11;
    constexpr int REFLECTION_PROBE_SLOT = 28;
    constexpr int DECAL_SSBO_BINDING = 10;

    if (anyLit)
    {
        auto& env = *ctx.environment;
        auto& skybox = env.GetSkybox();

        shader.setVec3("ambientColor", env.Lighting_AmbientColor);
        shader.setFloat("ambientIntensity", env.Lighting_AmbientIntensity);
        shader.setBool("useIBL", env.Lighting_IBL);
        shader.setFloat("iblIntensity", env.Lighting_IBLIntensity);

        if (env.Lighting_IBL && skybox.GetIrradianceMap() != 0)
        {
            shader.setInt("irradianceMap", IRRADIANCE_MAP_SLOT);
            glBindTextureUnit(IRRADIANCE_MAP_SLOT, skybox.GetIrradianceMap());
        }
        if (skybox.GetPrefilterMap() != 0)
        {
            shader.setInt("prefilterMap", PREFILTER_MAP_SLOT);
            glBindTextureUnit(PREFILTER_MAP_SLOT, skybox.GetPrefilterMap());
        }
        if (skybox.GetBRDFLUTTexture() != 0)
        {
            shader.setInt("brdfLUT", BRDF_LUT_SLOT);
            glBindTextureUnit(BRDF_LUT_SLOT, skybox.GetBRDFLUTTexture());
        }

        shader.setInt("reflectionProbeArray", REFLECTION_PROBE_SLOT);
        glBindTextureUnit(REFLECTION_PROBE_SLOT, ReflectionProbeManager::Get().GetCubeArrayTexture());

        if (anyShadows)
        {
            auto* dirShadowRes = frame.registry.Get(RenderTargetID::DirectionalShadowMap);
            auto* pointShadowRes = frame.registry.Get(RenderTargetID::PointShadowMap);
            auto* spotShadowRes = frame.registry.Get(RenderTargetID::SpotShadowMap);

            shader.setInt("shadowMap", DIR_SHADOW_MAP_SLOT);
            if (dirShadowRes)
                glBindTextureUnit(DIR_SHADOW_MAP_SLOT, dirShadowRes->id);

            shader.setInt("pointShadowMap", POINT_SHADOW_MAP_SLOT);
            if (pointShadowRes)
                glBindTextureUnit(POINT_SHADOW_MAP_SLOT, pointShadowRes->id);

            shader.setInt("spotShadowMap", SPOT_SHADOW_MAP_SLOT);
            if (spotShadowRes)
                glBindTextureUnit(SPOT_SHADOW_MAP_SLOT, spotShadowRes->id);
        }
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_InstanceSSBO);
    if (m_InstanceData.size() > m_SSBOCapacity)
    {
        m_SSBOCapacity = std::max(m_InstanceData.size(), m_SSBOCapacity * 2);
        glBufferData(GL_SHADER_STORAGE_BUFFER, m_SSBOCapacity * sizeof(DecalInstanceData), nullptr, GL_DYNAMIC_DRAW);
    }
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, m_InstanceData.size() * sizeof(DecalInstanceData), m_InstanceData.data());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, DECAL_SSBO_BINDING, m_InstanceSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    glBindVertexArray(m_CubeVAO);

    bool hasBoundTexture = false;
    bool hasBoundNormal = false;
    bool hasBoundRoughness = false;
    for (const auto& batch : m_Batches)
    {
        if (batch.textureID != 0)
        {
            glBindTextureUnit(2, batch.textureID);
            frame.stateCache.BindSampler(2, batch.samplerID);
            hasBoundTexture = true;
        }
        if (batch.normalTextureID != 0)
        {
            glBindTextureUnit(3, batch.normalTextureID);
            frame.stateCache.BindSampler(3, batch.samplerID);
            hasBoundNormal = true;
        }
        if (batch.roughnessTextureID != 0)
        {
            glBindTextureUnit(4, batch.roughnessTextureID);
            frame.stateCache.BindSampler(4, batch.samplerID);
            hasBoundRoughness = true;
        }
        shader.setInt("u_BaseInstance", static_cast<int>(batch.offset));
        glDrawArraysInstanced(GL_TRIANGLES, 0, 36, static_cast<GLsizei>(batch.count));
        frame.stats.RecordDraw(36, batch.count);
        frame.stats.decalCount += batch.count;
    }

    glBindVertexArray(0);
    glBindTextureUnit(0, 0);
    glBindTextureUnit(1, 0);
    if (hasBoundTexture)
    {
        frame.stateCache.BindSampler(2, 0);
        glBindTextureUnit(2, 0);
    }
    if (hasBoundNormal)
    {
        frame.stateCache.BindSampler(3, 0);
        glBindTextureUnit(3, 0);
    }
    if (hasBoundRoughness)
    {
        frame.stateCache.BindSampler(4, 0);
        glBindTextureUnit(4, 0);
    }
    if (anyShadows)
    {
        glBindTextureUnit(DIR_SHADOW_MAP_SLOT, 0);
        glBindTextureUnit(POINT_SHADOW_MAP_SLOT, 0);
        glBindTextureUnit(SPOT_SHADOW_MAP_SLOT, 0);
    }
    if (anyLit)
    {
        glBindTextureUnit(IRRADIANCE_MAP_SLOT, 0);
        glBindTextureUnit(PREFILTER_MAP_SLOT, 0);
        glBindTextureUnit(BRDF_LUT_SLOT, 0);
        glBindTextureUnit(REFLECTION_PROBE_SLOT, 0);
    }

    frame.stateCache.SetBlend(false);
    frame.stateCache.SetDepthTest(true);
    frame.stateCache.SetDepthWrite(true);
    frame.stateCache.SetCullMode(CullMode::Back);
}

}
