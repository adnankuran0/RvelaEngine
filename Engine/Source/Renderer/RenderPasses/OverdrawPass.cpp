#include "rvelapch.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUMaterial.h"
#include "OverdrawPass.h"
#include "Renderer/Impostors.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/RenderPipeline.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TerrainCache.h"
#include "Renderer/Camera.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TransformComponent.h"
#include <glm/gtc/type_ptr.hpp>

using namespace rv;

OverdrawPass::OverdrawPass(RenderPipeline* pipeline)
    : m_Pipeline(pipeline)
{
}

void OverdrawPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = ctx.viewportWidth > 0 ? ctx.viewportWidth : 1920;
    desc.height = ctx.viewportHeight > 0 ? ctx.viewportHeight : 1080;
    desc.hasDepth = false;
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Nearest, FramebufferWrapMode::ClampToEdge }
    };

    m_Framebuffer = Framebuffer(desc);
    frame.registry.Register(RenderTargetID::OverdrawTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}

void OverdrawPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (width == 0 || height == 0) return;
    if (m_Framebuffer.GetWidth() == width && m_Framebuffer.GetHeight() == height) return;

    m_Framebuffer.Resize(width, height);
    frame.registry.Register(RenderTargetID::OverdrawTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}

void OverdrawPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (!m_Pipeline || m_Pipeline->GetDebugBufferMode() != DebugBufferMode::Overdraw)
        return;

    if (m_Framebuffer.GetWidth() != ctx.viewportWidth || m_Framebuffer.GetHeight() != ctx.viewportHeight)
        OnResize(ctx.viewportWidth, ctx.viewportHeight, frame);

    m_Framebuffer.BindViewport();

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendEquation(GL_FUNC_ADD);

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    auto& state = frame.stateCache;

    auto BindMaterial = [&](Shader& shader, const GPUMaterial& mat) {
        const auto& d = mat.data;
        shader.setInt("transparencyMode", static_cast<int>(d.transparencyMode));
        shader.setFloat("alphaCutoff", d.alphaCutoff);
        shader.setVec4("albedoColor", d.albedoColor);
        shader.setVec2("UVScale", d.UVScale);
        shader.setVec2("UVOffset", d.UVOffset);

        shader.setBool("useAlbedoMap", mat.usesAlbedoMap);
        if (mat.usesAlbedoMap && mat.albedoTexID != 0)
        {
            shader.setInt("albedoMap", 0);
            state.BindTexture2D(0, mat.albedoTexID);
            state.BindSampler(0, mat.samplerID);
        }
        else
        {
            state.BindSampler(0, 0);
            state.BindTexture2D(0, 0);
        }
    };

    const glm::vec4 opaqueInc(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec4 transparentInc(0.0f, 1.0f, 0.0f, 0.0f);

    if (!frame.opaqueCommands.empty() || !frame.transparentCommands.empty())
    {
        Shader& shader = ShaderManager::Get("Overdraw");
        shader.use();

        auto RenderList = [&](const auto& commands, const glm::vec4& increment) {
            shader.setVec4("u_OverdrawIncrement", increment);
            for (const auto& cmd : commands)
            {
                if (!cmd.mesh || cmd.indexCount == 0 || !cmd.material)
                    continue;

                const auto& mat = *cmd.material;
                state.SetCullMode(mat.data.cullMode);
                shader.setMat4("model", cmd.worldMatrix);
                shader.setInt("billboardMode", static_cast<int>(mat.data.billboardMode));

                BindMaterial(shader, mat);
                cmd.mesh->Bind();
                glDrawElements(
                    GL_TRIANGLES,
                    cmd.indexCount,
                    GL_UNSIGNED_INT,
                    reinterpret_cast<const void*>(static_cast<uintptr_t>(cmd.indexOffset * sizeof(unsigned int)))
                );
            }
        };

        RenderList(frame.opaqueCommands, opaqueInc);
        RenderList(frame.transparentCommands, transparentInc);
    }

    if (!frame.skeletalOpaqueCommands.empty() || !frame.skeletalTransparentCommands.empty())
    {
        Shader& skeletalShader = ShaderManager::Get("Overdraw_Skeletal");
        skeletalShader.use();
        GLint boneLoc = glGetUniformLocation(skeletalShader.ID, "u_BoneMatrices");

        auto RenderSkeletalList = [&](const auto& commands, const glm::vec4& increment) {
            skeletalShader.setVec4("u_OverdrawIncrement", increment);
            for (const auto& cmd : commands)
            {
                if (!cmd.mesh || cmd.mesh->indexCount == 0 || !cmd.material)
                    continue;

                const auto& mat = *cmd.material;
                state.SetCullMode(mat.data.cullMode);
                skeletalShader.setMat4("model", cmd.worldMatrix);

                if (boneLoc != -1 && cmd.boneMatrices && cmd.boneCount > 0)
                    glUniformMatrix4fv(boneLoc, static_cast<GLsizei>(cmd.boneCount), GL_FALSE, glm::value_ptr(cmd.boneMatrices[0]));

                BindMaterial(skeletalShader, mat);
                cmd.mesh->Bind();
                glDrawElements(GL_TRIANGLES, cmd.mesh->indexCount, GL_UNSIGNED_INT, 0);
            }
        };

        RenderSkeletalList(frame.skeletalOpaqueCommands, opaqueInc);
        RenderSkeletalList(frame.skeletalTransparentCommands, transparentInc);
    }

    if (!frame.terrainCommands.empty() && ctx.camera)
    {
        Shader& terrainShader = ShaderManager::Get("TerrainGeometry_Overdraw");
        state.SetCullMode(CullMode::Back);

        std::vector<TerrainCDLODInstance> instances;
        instances.reserve(256);

        for (const auto& command : frame.terrainCommands)
        {
            if (!command.asset || !command.terrain || !command.transform)
                continue;
            if (command.worldAABB.IsValid() && !ctx.camera->Intersects(command.worldAABB))
                continue;

            TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
            if (!gpu)
                continue;

            TerrainCache::Get().SelectCDLODNodes(
                *gpu,
                *command.asset,
                command.worldMatrix,
                ctx.camera->Position,
                &ctx.camera->frustum,
                command.terrain->lodDistanceMultiplier,
                command.terrain->maxLODLevels,
                instances
            );
            if (!instances.empty())
            {
                terrainShader.use();
                terrainShader.setUInt("u_EntityID", command.entityId);
                terrainShader.setBool("u_ReceiveShadows", command.terrain->receiveShadows);
                TerrainCache::Get().BindTerrainUniformsAndTextures(
                    terrainShader,
                    *gpu,
                    *command.asset,
                    *command.transform,
                    *command.terrain,
                    ctx.camera->Position,
                    false
                );
                TerrainCache::Get().DrawInstancedPatches(instances);
                TerrainCache::UnbindTerrainTextures(false);
            }

            entt::entity ent = static_cast<entt::entity>(command.entityId);
            TerrainCache::Get().RenderTreesGeometry(*gpu, *command.asset, *command.transform, *command.terrain, *ctx.camera, ent, false, true);
            TerrainCache::Get().RenderGrassGeometry(*gpu, *command.asset, *command.terrain, ent, false, true);
        }
        state.Reset();
    }

    for (auto group : Impostors::groups)
    {
        if (!Impostors::HasDraws(group)) continue;
        auto& shader = ShaderManager::Get(group == Impostors::Group::Fast ? "ImpostorOverdrawFast" :
                group == Impostors::Group::Parallax ? "ImpostorOverdrawParallax" : "ImpostorOverdraw");
        Impostors::Draw(shader, frame, false, group);
    }
    state.BindSampler(0, 0);
    state.BindTexture2D(0, 0);
    state.SetCullMode(CullMode::Back);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    frame.registry.Register(RenderTargetID::OverdrawTexture, { RenderResourceType::Texture, m_Framebuffer.GetColorAttachment(0) });
}
