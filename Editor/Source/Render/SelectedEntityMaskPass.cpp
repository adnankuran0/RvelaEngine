#include "editorpch.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUMaterial.h"
#include "Scene/Components.h"
#include "rvelapch.h"
#include "SelectedEntityMaskPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Renderer.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Camera.h"
#include "Scene/Scene.h"
#include "UI/UISystem.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TerrainCache.h"
#include <unordered_set>

using namespace rv;

void SelectedEntityMaskPass::Init(const RenderContext& ctx, RenderFrame& frame) {
    glGenFramebuffers(1, &m_Framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);

    glGenTextures(1, &o_MaskTexture);
    glBindTexture(GL_TEXTURE_2D, o_MaskTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, ctx.viewportWidth, ctx.viewportHeight,
        0, GL_RG, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, o_MaskTexture, 0);

    GLenum drawBuffers = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &drawBuffers);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        LOG_ERROR("SelectedEntityMaskPass FBO not complete");
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    m_CurrentWidth = ctx.viewportWidth;
    m_CurrentHeight = ctx.viewportHeight;

    frame.registry.Register(RenderTargetID::SelectedEntityMask, { RenderResourceType::Texture, o_MaskTexture });
    frame.registry.Register(RenderTargetID::SelectedEntityMaskFBO, { RenderResourceType::Framebuffer, m_Framebuffer });
}

void SelectedEntityMaskPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame) {
    if (width == m_CurrentWidth && height == m_CurrentHeight)
        return;

    m_CurrentWidth = width;
    m_CurrentHeight = height;

    if (o_MaskTexture != 0) {
        glBindTexture(GL_TEXTURE_2D, o_MaskTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, width, height,
            0, GL_RG, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    frame.registry.Register(RenderTargetID::SelectedEntityMask, { RenderResourceType::Texture, o_MaskTexture });
    frame.registry.Register(RenderTargetID::SelectedEntityMaskFBO, { RenderResourceType::Framebuffer, m_Framebuffer });
}

void SelectedEntityMaskPass::Execute(const RenderContext& ctx, RenderFrame& frame) {
    if (ctx.scene->GetState() != SceneState::EDIT && ctx.scene->GetState() != SceneState::PAUSE)
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    GLfloat clearColor[] = { 0.0f, 0.0f, 0.0f, 0.0f };
    glClearBufferfv(GL_COLOR, 0, clearColor);

    if (m_SelectedEntities.empty()) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }

    auto& opaqueCommands = frame.opaqueCommands;
    auto& transparentCommands = frame.transparentCommands;
    auto& skeletalOpaqueCommands = frame.skeletalOpaqueCommands;
    auto& skeletalTransparentCommands = frame.skeletalTransparentCommands;

    glDepthMask(GL_FALSE);

    auto ApplyCullMode = [](CullMode mode) {
        if (mode == CullMode::Disabled) {
            glDisable(GL_CULL_FACE);
        }
        else {
            glEnable(GL_CULL_FACE);
            glCullFace(mode == CullMode::Back ? GL_BACK : GL_FRONT);
        }
    };

    auto BindMaterial = [](Shader& shader, const GPUMaterial& mat) {
        const auto& d = mat.data;
        shader.setInt("transparencyMode", static_cast<int>(d.transparencyMode));
        shader.setFloat("alphaCutoff", d.alphaCutoff);
        shader.setVec4("albedoColor", d.albedoColor);
        shader.setVec2("UVScale", d.UVScale);
        shader.setVec2("UVOffset", d.UVOffset);

        bool useAlb = mat.usesAlbedoMap && mat.albedoTexID != 0;
        shader.setBool("useAlbedoMap", useAlb);
        if (useAlb) {
            shader.setInt("albedoMap", 0);
            glBindTextureUnit(0, mat.albedoTexID);
            glBindSampler(0, mat.samplerID);
        }
        else {
            glBindSampler(0, 0);
            glBindTextureUnit(0, 0);
        }
        return useAlb;
    };

    std::unordered_set<entt::entity> allSelected;
    auto CollectEntitiesRecursive = [&](auto self, entt::entity e) -> void {
        if (e == entt::null || !ctx.scene->GetRegistry().valid(e)) return;
        if (!allSelected.insert(e).second) return;
        if (ctx.scene->HasComponent<SceneTreeComponent>(e)) {
            const auto& stc = ctx.scene->GetComponent<SceneTreeComponent>(e);
            for (auto child : stc.children) {
                self(self, child);
            }
        }
    };
    for (auto e : m_SelectedEntities) {
        CollectEntitiesRecursive(CollectEntitiesRecursive, e);
    }

    // If multiple meshes are selected show only the collective AABB
    int totalMeshes = 0;
    auto& reg = ctx.scene->GetRegistry();
    for (auto e : allSelected) {
        if (reg.all_of<MeshRendererComponent>(e) || reg.all_of<SkeletalMeshRendererComponent>(e) || reg.all_of<TerrainComponent>(e)) {
            totalMeshes++;
        }
    }

    if (totalMeshes > 1 || m_SelectedEntities.size() > 1) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }

    auto RenderSelectedMeshes = [&]() {
        {
            Shader& shader = ShaderManager::Get("Mask");
            shader.use();
            shader.setVec4("u_Color", glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));

            auto RenderMaskList = [&](const auto& commands) {
                for (auto& command : commands) {
                    if (allSelected.find(static_cast<entt::entity>(command.entityId)) == allSelected.end())
                        continue;
                    if (!command.mesh || !command.material) continue;

                    const auto& mat = *command.material;
                    ApplyCullMode(mat.data.cullMode);

                    shader.setMat4("model", command.worldMatrix);
                    shader.setInt("billboardMode", static_cast<int>(mat.data.billboardMode));

                    bool useAlb = BindMaterial(shader, mat);

                    command.mesh->Bind();
                    glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);

                    if (useAlb) glBindSampler(0, 0);
                }
            };

            RenderMaskList(opaqueCommands);
            RenderMaskList(transparentCommands);
        }

        if (!frame.terrainCommands.empty() && ctx.camera)
        {
            Shader& terrainMaskShader = ShaderManager::Get("TerrainMask");
            terrainMaskShader.use();
            terrainMaskShader.setVec4("u_Color", glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);

            std::vector<TerrainCDLODInstance> instances;
            for (const auto& command : frame.terrainCommands)
            {
                if (allSelected.find(static_cast<entt::entity>(command.entityId)) == allSelected.end())
                    continue;
                if (!command.asset || !command.terrain || !command.transform)
                    continue;

                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;

                TerrainCache::Get().SelectCDLODNodes(
                    *gpu,
                    *command.asset,
                    command.transform->GetWorldMatrix(),
                    ctx.camera->Position,
                    &ctx.camera->frustum,
                    command.terrain->lodDistanceMultiplier,
                    command.terrain->maxLODLevels,
                    instances
                );
                if (instances.empty())
                    continue;

                TerrainCache::Get().BindTerrainUniformsAndTextures(
                    terrainMaskShader,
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
        }

        if (!skeletalOpaqueCommands.empty() || !skeletalTransparentCommands.empty())
        {
            Shader& skeletalShader = ShaderManager::Get("Mask_Skeletal");
            skeletalShader.use();
            skeletalShader.setVec4("u_Color", glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));

            GLint boneLoc = glGetUniformLocation(skeletalShader.ID, "u_BoneMatrices");

            auto RenderSkeletalMaskList = [&](const auto& commands) {
                for (auto& command : commands) {
                    if (allSelected.find(static_cast<entt::entity>(command.entityId)) == allSelected.end())
                        continue;
                    if (!command.mesh || command.mesh->indexCount == 0 || !command.material) continue;

                    const auto& mat = *command.material;
                    ApplyCullMode(mat.data.cullMode);

                    skeletalShader.setMat4("model", command.worldMatrix);

                    if (boneLoc != -1 && command.boneMatrices && command.boneCount > 0)
                    {
                        glUniformMatrix4fv(
                            boneLoc,
                            static_cast<GLsizei>(command.boneCount),
                            GL_FALSE,
                            glm::value_ptr(command.boneMatrices[0])
                        );
                    }

                    bool useAlb = BindMaterial(skeletalShader, mat);

                    command.mesh->Bind();
                    glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);

                    if (useAlb) glBindSampler(0, 0);
                }
            };

            RenderSkeletalMaskList(skeletalOpaqueCommands);
            RenderSkeletalMaskList(skeletalTransparentCommands);
        }
    };

    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (depthTexRes)
    {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    }

    if (depthTexRes)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-2.0f, -4.0f);
    }
    else
    {
        glDisable(GL_DEPTH_TEST);
    }
    glColorMask(GL_TRUE, GL_FALSE, GL_FALSE, GL_FALSE);
    RenderSelectedMeshes();

    if (depthTexRes)
    {
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    glDisable(GL_DEPTH_TEST);
    glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_FALSE);
    RenderSelectedMeshes();

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (depthTexRes)
    {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    }

    if (ctx.scene)
    {
        for (auto entity : allSelected)
        {
            if (entity != entt::null && ctx.scene->HasComponent<RectTransformComponent>(entity))
            {
                ctx.scene->GetUISystem().RenderSelectionMask(ctx.scene, entity, static_cast<float>(ctx.viewportWidth), static_cast<float>(ctx.viewportHeight));
            }
        }
    }

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    frame.registry.Register(RenderTargetID::SelectedEntityMask, { RenderResourceType::Texture, o_MaskTexture });
    frame.registry.Register(RenderTargetID::SelectedEntityMaskFBO, { RenderResourceType::Framebuffer, m_Framebuffer });
}
