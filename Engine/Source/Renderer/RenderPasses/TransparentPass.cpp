#include "rvelapch.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUMaterial.h"
#include "TransparentPass.h"
#include "Core/Log.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Camera.h"
#include "Scene/Environment.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/MaterialBinder.h"
#include "Core/Time.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <type_traits>

using namespace rv;

void TransparentPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
}

TransparentPass::~TransparentPass()
{
}

void TransparentPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    auto& commands = frame.transparentCommands;
    auto& skeletalCommands = frame.skeletalTransparentCommands;
    auto& resourceRegistry = frame.registry;
    auto& state = frame.stateCache;

    GLuint screenFBO = resourceRegistry.GetID(RenderTargetID::ScreenBuffer);
    GLuint intermediateFBO = resourceRegistry.GetID(RenderTargetID::IntermediateBuffer);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST
    );

    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    if (!commands.empty() || !skeletalCommands.empty())
    {
        GLuint i_DirectionalShadowMap = resourceRegistry.GetID(RenderTargetID::DirectionalShadowMap);
        GLuint i_PointShadowMap = resourceRegistry.GetID(RenderTargetID::PointShadowMap);
        GLuint screenTexID = resourceRegistry.GetID(RenderTargetID::ScreenTexture);
        GLuint depthTexID = resourceRegistry.GetID(RenderTargetID::DepthTexture);
        GLuint normalTexID = resourceRegistry.GetID(RenderTargetID::NormalTexture);

        constexpr int DIR_SHADOW_MAP_SLOT = 6;
        constexpr int POINT_SHADOW_MAP_SLOT = 7;
        constexpr int ARM_MAP_SLOT = 12;
        constexpr int EMISSIVE_MAP_SLOT = 18;

        auto& env = *ctx.environment;
        auto& skybox = env.GetSkybox();
        const float currentTime = static_cast<float>(Time::GetCurrentTime());

        auto BindGlobalTexturesAndUniforms = [&](Shader& shader) {
            shader.use();
            shader.setInt("shadowMap", DIR_SHADOW_MAP_SLOT);
            glBindTextureUnit(DIR_SHADOW_MAP_SLOT, i_DirectionalShadowMap);

            shader.setInt("pointShadowMap", POINT_SHADOW_MAP_SLOT);
            glBindTextureUnit(POINT_SHADOW_MAP_SLOT, i_PointShadowMap);

            shader.setInt("irradianceMap", 8);
            shader.setInt("prefilterMap", 9);
            shader.setInt("brdfLUT", 10);
            shader.setFloat("iblIntensity", env.Lighting_IBLIntensity);
            shader.setBool("useIBL", env.Lighting_IBL);
            shader.setVec3("ambientColor", env.Lighting_AmbientColor);
            shader.setFloat("ambientIntensity", env.Lighting_AmbientIntensity);

            glBindTextureUnit(8, skybox.GetIrradianceMap());
            glBindTextureUnit(9, skybox.GetPrefilterMap());
            glBindTextureUnit(10, skybox.GetBRDFLUTTexture());

            if (screenTexID != 0)
            {
                shader.setInt("u_EngineScreenTexture", 14);
                glBindTextureUnit(14, screenTexID);
            }
            if (depthTexID != 0)
            {
                shader.setInt("u_EngineDepthTexture", 15);
                glBindTextureUnit(15, depthTexID);
            }
            if (normalTexID != 0)
            {
                shader.setInt("u_EngineNormalTexture", 16);
                glBindTextureUnit(16, normalTexID);
            }
        };

        auto SetupMaterial = [&](Shader& shader, const GPUMaterial& mat) {
            mat.BindUBO();
            auto bindMap = [&](const char* uniformName, uint32_t slot, bool used, GLuint texID) {
                if (used && texID != 0)
                {
                    shader.setInt(uniformName, static_cast<int>(slot));
                    state.BindTexture2D(slot, texID);
                    state.BindSampler(slot, mat.samplerID);
                }
                else
                {
                    state.BindSampler(slot, 0);
                    state.BindTexture2D(slot, 0);
                }
            };

            bindMap("albedoMap", 0, mat.usesAlbedoMap, mat.albedoTexID);
            bindMap("normalMap", 1, mat.usesNormalMap, mat.normalTexID);
            bindMap("metallicMap", 2, mat.usesMetallicMap, mat.metallicTexID);
            bindMap("roughnessMap", 3, mat.usesRoughnessMap, mat.roughnessTexID);
            bindMap("aoMap", 4, mat.usesAOMap, mat.aoTexID);
            bindMap("heightMap", 5, mat.usesHeightMap, mat.heightTexID);
            bindMap("armMap", ARM_MAP_SLOT, mat.usesARMMap, mat.armTexID);
            bindMap("emissiveMap", EMISSIVE_MAP_SLOT, mat.usesEmissiveMap, mat.emissiveTexID);
        };

        auto CleanupMaterialSamplers = [&]() {
            for (uint32_t slot = 0; slot < 6; ++slot)
                state.BindSampler(slot, 0);
            state.BindSampler(ARM_MAP_SLOT, 0);
            for (uint32_t slot = 13; slot < 28; ++slot)
            {
                state.BindSampler(slot, 0);
                state.BindTexture2D(slot, 0);
            }
        };

        auto UpdateScreenTexture = [&]() {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
            glBlitFramebuffer(
                0, 0, ctx.viewportWidth, ctx.viewportHeight,
                0, 0, ctx.viewportWidth, ctx.viewportHeight,
                GL_COLOR_BUFFER_BIT, GL_NEAREST
            );
            glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
            glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);
        };

        state.SetDepthTest(true);
        state.SetDepthWrite(false);

        auto RenderTransparentList = [&](const auto& list, Shader& defaultShader, auto skeletalTag)
        {
            constexpr bool kSkeletal = decltype(skeletalTag)::value;
            if (list.empty()) return;

            BindGlobalTexturesAndUniforms(defaultShader);
            Shader* lastBoundShader = &defaultShader;
            GLint defaultBoneLoc = kSkeletal ? glGetUniformLocation(defaultShader.ID, "u_BoneMatrices") : -1;

            if (ctx.wireframe)
                state.SetWireframe(true);

            for (const auto& command : list)
            {
                if (!command.mesh || !command.material) continue;
                if constexpr (kSkeletal)
                {
                    if (command.mesh->indexCount == 0) continue;
                }
                else
                {
                    if (command.indexCount == 0) continue;
                }

                const GPUMaterial& mat = *command.material;
                Shader* customShader = nullptr;
                const ShaderAsset* customAsset = nullptr;
                if (mat.customShaderSet && mat.customShaderSet->IsValid())
                {
                    customShader = kSkeletal ? mat.customShaderSet->skeletalShader.get()
                                             : mat.customShaderSet->staticShader.get();
                    if (customShader)
                        customAsset = mat.customShaderAsset.get();
                }

                CullMode cull = (customAsset && customAsset->renderModes.hasCullMode)
                    ? customAsset->renderModes.cullMode
                    : mat.data.cullMode;
                BlendMode blend = (customAsset && customAsset->renderModes.hasBlendMode)
                    ? customAsset->renderModes.blendMode
                    : mat.data.blendMode;

                state.SetCullMode(cull);
                state.SetBlend(true, blend);
                state.SetDepthTest(!(customAsset && customAsset->renderModes.depthTestDisabled));
                state.SetDepthWrite(customAsset && customAsset->renderModes.depthDrawAlways);
                state.SetWireframe(ctx.wireframe || (customAsset && customAsset->renderModes.wireframe));

                Shader* currentShader = customShader ? customShader : &defaultShader;
                if (customShader && customAsset)
                {
                    bool usesScreenTexture = false;
                    for (const auto& uDef : customAsset->uniforms)
                    {
                        if (uDef.engineTexture == EngineTextureType::Screen)
                        {
                            usesScreenTexture = true;
                            break;
                        }
                    }
                    if (!usesScreenTexture && customAsset->source.find("SCREEN_TEXTURE") != std::string::npos)
                        usesScreenTexture = true;

                    if (usesScreenTexture)
                        UpdateScreenTexture();

                    if (usesScreenTexture || currentShader != lastBoundShader)
                    {
                        BindGlobalTexturesAndUniforms(*currentShader);
                        lastBoundShader = currentShader;
                    }
                    if (customAsset->isLit)
                        currentShader->setBool("receiveShadows", mat.data.receiveShadows);
                    MaterialBinder::BindCustomUniforms(*currentShader, mat, 18, 28, true);
                }
                else
                {
                    if (lastBoundShader != &defaultShader)
                    {
                        BindGlobalTexturesAndUniforms(defaultShader);
                        lastBoundShader = &defaultShader;
                    }
                    SetupMaterial(defaultShader, mat);
                }

                currentShader->setMat4("model", command.worldMatrix);
                currentShader->setMat3("normalMatrix", command.normalMatrix);
                currentShader->setFloat("u_Time", currentTime);
                currentShader->setVec2("UVScale", mat.data.UVScale);
                currentShader->setVec2("UVOffset", mat.data.UVOffset);

                if constexpr (kSkeletal)
                {
                    GLint boneLoc = customShader ? glGetUniformLocation(currentShader->ID, "u_BoneMatrices") : defaultBoneLoc;
                    if (boneLoc != -1 && command.boneMatrices && command.boneCount > 0)
                    {
                        GLsizei uploadCount = static_cast<GLsizei>(std::min<size_t>(command.boneCount, MAX_BONES));
                        glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE, glm::value_ptr(command.boneMatrices[0]));
                    }
                }

                command.mesh->Bind();
                if constexpr (kSkeletal)
                {
                    glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);
                    frame.stats.RecordDraw(command.mesh->indexCount);
                    frame.stats.skeletalMeshCount++;
                }
                else
                {
                    glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(static_cast<uintptr_t>(command.indexOffset * sizeof(unsigned int))));
                    frame.stats.RecordDraw(command.indexCount);
                    frame.stats.meshCount++;
                }

                CleanupMaterialSamplers();
            }
        };

        RenderTransparentList(commands, ShaderManager::Get("PBR"), std::false_type{});
        RenderTransparentList(skeletalCommands, ShaderManager::Get("PBR_Skeletal"), std::true_type{});

        state.SetWireframe(false);
        state.SetDepthTest(true);
        state.SetDepthWrite(true);
        state.SetBlend(false);
        state.SetCullMode(CullMode::Back);
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, screenFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, intermediateFBO);
    glBlitFramebuffer(
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        0, 0, ctx.viewportWidth, ctx.viewportHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST
    );
}
