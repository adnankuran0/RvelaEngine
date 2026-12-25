#include "rvelapch.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUMaterial.h"
#include "Asset/Types/MaterialData.h"
#include "ParticlePass.h"
#include "Renderer/ShaderManager.h"
#include "Core/Log.h"
#include "Asset/AssetManager.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Camera.h"
#include "Scene/Environment.h"
#include "Scene/Systems/ParticleSystem.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <glm/gtx/norm.hpp>

namespace rv {

ParticlePass::~ParticlePass()
{
    if (m_InstanceSSBO != 0)
    {
        glDeleteBuffers(1, &m_InstanceSSBO);
    }
}

void ParticlePass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    glCreateBuffers(1, &m_InstanceSSBO);
}

void ParticlePass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    auto& pCommands = frame.particleCommands;
    if (pCommands.empty()) return;

    auto& resourceRegistry = frame.registry;
    auto screenFBO = resourceRegistry.GetID(RenderTargetID::ScreenBuffer);
    auto intermediateFBO = resourceRegistry.GetID(RenderTargetID::IntermediateBuffer);

    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    auto& packedData = ctx.scene->GetParticleSystem().GetPackedInstanceBuffer();

    glm::vec3 camPos = ctx.camera->Position;
    for (const auto& cmd : pCommands)
    {
        if (cmd.instanceCount <= 1 || !cmd.material) continue;
        if (cmd.material->data.blendMode != BlendMode::Mix) continue;

        auto begin = packedData.begin() + cmd.instanceOffset;
        auto end = begin + cmd.instanceCount;

        std::sort(begin, end, [&camPos](const ParticleInstanceData& a, const ParticleInstanceData& b) {
            float da = glm::length2(glm::vec3(a.positionAndScale) - camPos);
            float db = glm::length2(glm::vec3(b.positionAndScale) - camPos);
            return da > db;
            });
    }

    glNamedBufferData(m_InstanceSSBO, packedData.size() * sizeof(ParticleInstanceData), packedData.data(), GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_InstanceSSBO);

    Shader& shader = ShaderManager::Get("Particle");
    shader.use();

    auto& env = *ctx.environment;
    shader.setVec3("ambientColor", env.Lighting_AmbientColor);
    shader.setFloat("ambientIntensity", env.Lighting_AmbientIntensity);

    auto i_DirectionalShadowMap = resourceRegistry.GetID(RenderTargetID::DirectionalShadowMap);
    auto i_PointShadowMap = resourceRegistry.GetID(RenderTargetID::PointShadowMap);

    constexpr int DIR_SHADOW_MAP_SLOT = 6;
    constexpr int POINT_SHADOW_MAP_SLOT = 7;

    shader.setInt("shadowMap", DIR_SHADOW_MAP_SLOT);
    glBindTextureUnit(DIR_SHADOW_MAP_SLOT, i_DirectionalShadowMap);

    shader.setInt("pointShadowMap", POINT_SHADOW_MAP_SLOT);
    glBindTextureUnit(POINT_SHADOW_MAP_SLOT, i_PointShadowMap);

    frame.stateCache.SetDepthTest(true);
    frame.stateCache.SetDepthWrite(false);

    for (const auto& cmd : pCommands) {
        if (!cmd.material || !cmd.mesh) continue;
        const auto& mat = *cmd.material;
        const auto& d = mat.data;

        frame.stateCache.SetCullMode(d.cullMode);
        frame.stateCache.SetBlend(true, d.blendMode);

        shader.setVec4("albedoColor", d.albedoColor);
        shader.setVec3("emmisiveColor", d.emissiveColor);
        shader.setFloat("emmisiveIntensity", d.emissiveIntensity);
        shader.setInt("transparencyMode", static_cast<int>(d.transparencyMode));
        shader.setFloat("alphaCutoff", d.alphaCutoff);

        shader.setVec2("UVScale", d.UVScale);
        shader.setVec2("UVOffset", d.UVOffset);

        shader.setBool("receiveShadows", d.receiveShadows);
        shader.setInt("shadingMode", static_cast<int>(d.shadingMode));
        shader.setInt("billboardMode", static_cast<int>(d.billboardMode));
        shader.setInt("instanceOffset", cmd.instanceOffset);

        if (mat.usesAlbedoMap && mat.albedoTexID != 0) {
            shader.setInt("albedoMap", 0);
            frame.stateCache.BindTexture2D(0, mat.albedoTexID);
            frame.stateCache.BindSampler(0, mat.samplerID);
            shader.setBool("useAlbedoMap", true);
        }
        else {
            shader.setBool("useAlbedoMap", false);
            frame.stateCache.BindSampler(0, 0);
        }

        cmd.mesh->Bind();
        glDrawElementsInstanced(GL_TRIANGLES, cmd.mesh->indexCount, GL_UNSIGNED_INT, 0, cmd.instanceCount);
        frame.stats.RecordDraw(cmd.mesh->indexCount, cmd.instanceCount);
        frame.stats.particleCount += cmd.instanceCount;

        frame.stateCache.BindSampler(0, 0);
    }

    frame.stateCache.BindSampler(0, 0);
    frame.stateCache.BindTexture2D(0, 0);

    frame.stateCache.SetDepthWrite(true);
    frame.stateCache.SetBlend(false);
    frame.stateCache.SetCullMode(CullMode::Back);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST
    );
}

}
