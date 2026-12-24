#include "rvelapch.h"
#include "Core/Profiler.h"
#include "ShadowPass.h"
#include <utility>
#include "Renderer/RenderContext.h"
#include "Renderer/RenderTypes.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TerrainCache.h"
#include "Renderer/Renderer.h"
#include "Renderer/MaterialBinder.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Core/ProjectManager.h"
#include "Core/Time.h"
#include "Asset/Types/ShaderAsset.h"
#include "Scene/Scene.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <tuple>
#include <vector>

using namespace rv;

namespace
{
    struct ShadowCaster
    {
        const ShaderAsset* custom = nullptr;
        Shader* shader = nullptr;
        uintptr_t shaderKey = 0;
        uintptr_t materialKey = 0;
        uint32_t skeletonKey = 0;
        uintptr_t meshKey = 0;
        uint32_t index = 0;
    };

    std::vector<ShadowCaster> g_DirSpotStatic;
    std::vector<ShadowCaster> g_DirSpotSkeletal;
    std::vector<ShadowCaster> g_PointStatic;
    std::vector<ShadowCaster> g_PointSkeletal;
    std::vector<ShadowCaster> g_LightStatic;
    std::vector<ShadowCaster> g_LightSkeletal;
    bool g_DirSpotBuilt = false;
    bool g_PointBuilt = false;

    template<bool Skeletal, typename Cmds>
    void BuildCasters(Cmds& commands, bool pointKind, std::vector<ShadowCaster>& out)
    {
        out.clear();
        out.reserve(commands.size());

        for (uint32_t i = 0; i < static_cast<uint32_t>(commands.size()); ++i)
        {
            const auto& command = commands[i];
            if (!command.mesh || !command.material) continue;
            if constexpr (Skeletal)
            {
                if (command.mesh->indexCount == 0) continue;
            }
            else
            {
                if (command.indexCount == 0) continue;
            }

            const GPUMaterial& mat = *command.material;
            if (mat.data.transparencyMode == TransparencyMode::Alpha) continue;

            ShadowCaster c;
            c.index = i;

            if (mat.customShaderSet && mat.customShaderSet->IsValid())
            {
                Shader* s = nullptr;
                if constexpr (Skeletal)
                    s = pointKind ? mat.customShaderSet->skeletalPointShadowShader.get() : mat.customShaderSet->skeletalDirectionalShadowShader.get();
                else
                    s = pointKind ? mat.customShaderSet->pointShadowShader.get() : mat.customShaderSet->directionalShadowShader.get();
                if (s)
                {
                    c.custom = mat.customShaderAsset.get();
                    c.shader = s;
                }
            }

            c.shaderKey = reinterpret_cast<uintptr_t>(c.shader);
            c.materialKey = reinterpret_cast<uintptr_t>(command.material.get());
            c.meshKey = reinterpret_cast<uintptr_t>(command.mesh.get());
            if constexpr (Skeletal)
                c.skeletonKey = command.skeletonSortId;

            out.push_back(c);
        }

        std::sort(out.begin(), out.end(), [](const ShadowCaster& a, const ShadowCaster& b) {
            return std::tie(a.shaderKey, a.materialKey, a.skeletonKey, a.meshKey)
                < std::tie(b.shaderKey, b.materialKey, b.skeletonKey, b.meshKey);
            });
    }

    void EnsureDirSpotCasters(RenderFrame& frame)
    {
        if (g_DirSpotBuilt) return;
        BuildCasters<false>(frame.shadowOpaqueCommands, false, g_DirSpotStatic);
        BuildCasters<true>(frame.shadowSkeletalOpaqueCommands, false, g_DirSpotSkeletal);
        g_DirSpotBuilt = true;
    }

    void EnsurePointCasters(RenderFrame& frame)
    {
        if (g_PointBuilt) return;
        BuildCasters<false>(frame.shadowOpaqueCommands, true, g_PointStatic);
        BuildCasters<true>(frame.shadowSkeletalOpaqueCommands, true, g_PointSkeletal);
        g_PointBuilt = true;
    }

    bool BindShadowMaterial(Shader& shader, const GPUMaterial& mat, int& lastTransparencyMode, int& lastUseAlbedo)
    {
        mat.BindUBO();
        const auto& d = mat.data;
        auto transMode = d.transparencyMode;
        bool isMasked = (transMode == TransparencyMode::AlphaScissor || transMode == TransparencyMode::DepthPrepass);
        int tModeInt = static_cast<int>(transMode);

        if (tModeInt != lastTransparencyMode)
        {
            shader.setInt("transparencyMode", tModeInt);
            lastTransparencyMode = tModeInt;
        }

        if (isMasked)
        {
            shader.setFloat("alphaCutoff", d.alphaCutoff);
            shader.setVec4("albedoColor", d.albedoColor);
            shader.setVec2("UVScale", d.UVScale);
            shader.setVec2("UVOffset", d.UVOffset);

            bool useAlb = mat.usesAlbedoMap && mat.albedoTexID != 0;
            if (static_cast<int>(useAlb) != lastUseAlbedo)
            {
                shader.setBool("useAlbedoMap", useAlb);
                lastUseAlbedo = useAlb ? 1 : 0;
            }
            if (useAlb)
            {
                shader.setInt("albedoMap", 0);
                glBindTextureUnit(0, mat.albedoTexID);
                glBindSampler(0, mat.samplerID);
                return true;
            }
        }
        else if (lastUseAlbedo != 0)
        {
            shader.setBool("useAlbedoMap", false);
            lastUseAlbedo = 0;
        }

        return false;
    }

    template<bool Skeletal, typename Cmds, typename PassBindFn, typename VisibleFn>
    void DrawShadowCasters(RenderFrame& frame, Cmds& commands, const std::vector<ShadowCaster>& casters, Shader& defaultShader,
        bool reverseCull, bool allowInstancing, PassBindFn&& bindPass, VisibleFn&& isVisible,
        bool useCameraLOD = false)
    {
        if (casters.empty())
            return;

        // Cached maps must not depend on the camera distance at the time of capture.
        auto indexRange = [useCameraLOD](const RenderCommand& cmd) -> std::pair<uint32_t, uint32_t> {
            if (!useCameraLOD && !cmd.mesh->lods.empty())
                return { cmd.mesh->lods.front().indexCount, cmd.mesh->lods.front().indexOffset };
            return { cmd.indexCount, cmd.indexOffset };
        };

        int cullState = -1;
        auto setCull = [&](CullMode mode) {
            int v = (mode == CullMode::Disabled) ? 0 : (mode == CullMode::Back ? 1 : 2);
            if (v == cullState) return;
            if (v == 0)
            {
                glDisable(GL_CULL_FACE);
            }
            else
            {
                glEnable(GL_CULL_FACE);
                const bool back = (mode == CullMode::Back);
                glCullFace((back != reverseCull) ? GL_BACK : GL_FRONT);
            }
            cullState = v;
        };

        const std::vector<ShadowCaster>* activeCasters = &casters;
        bool checkVisibility = true;
        static std::vector<ShadowCaster> s_CustomCasters;

        if constexpr (!Skeletal)
        {
            if (allowInstancing)
            {
                struct ShadowBatch
                {
                    const RenderCommand* cmd;
                    uint32_t instanceOffset;
                    uint32_t instanceCount;
                };
                static std::vector<ShadowBatch> s_Batches;

                frame.instanceScratch.clear();
                s_Batches.clear();
                s_CustomCasters.clear();

                for (const ShadowCaster& item : casters)
                {
                    const auto& command = commands[item.index];
                    if (!isVisible(command)) continue;
                    if (item.shader != nullptr)
                    {
                        s_CustomCasters.push_back(item);
                        continue;
                    }

                    uint32_t idx = static_cast<uint32_t>(frame.instanceScratch.size());
                    GPUInstanceData inst{};
                    inst.model = command.worldMatrix;
                    inst.normalMat4 = glm::mat4(1.0f);
                    inst.entityId = command.entityId;
                    inst.visibilityFade = command.visibilityFade;
                    frame.instanceScratch.push_back(inst);

                    if (!s_Batches.empty() && s_Batches.back().cmd->CanBatchWith(command))
                        s_Batches.back().instanceCount++;
                    else
                        s_Batches.push_back({ &command, idx, 1 });
                }

                if (!s_Batches.empty())
                {
                    frame.instanceBuffer.Upload(frame.instanceScratch);
                    frame.instanceBuffer.Bind();

                    defaultShader.use();
                    bindPass(defaultShader);
                    defaultShader.setInt("u_UseInstancing", 1);

                    const GPUMaterial* lastMat = nullptr;
                    const GPUMesh* lastMesh = nullptr;
                    bool samplerBound = false;

                    for (const auto& batch : s_Batches)
                    {
                        const auto& command = *batch.cmd;
                        const GPUMaterial& mat = *command.material;

                        if (&mat != lastMat)
                        {
                            if (samplerBound)
                            {
                                glBindSampler(0, 0);
                                samplerBound = false;
                            }
                            setCull(mat.data.cullMode);
                            mat.BindUBO();
                            bool isMasked = (mat.data.transparencyMode == TransparencyMode::AlphaScissor ||
                                             mat.data.transparencyMode == TransparencyMode::DepthPrepass);
                            if (isMasked && mat.usesAlbedoMap && mat.albedoTexID != 0)
                            {
                                defaultShader.setInt("albedoMap", 0);
                                glBindTextureUnit(0, mat.albedoTexID);
                                glBindSampler(0, mat.samplerID);
                                samplerBound = true;
                            }
                            lastMat = &mat;
                        }

                        if (command.mesh.get() != lastMesh)
                        {
                            command.mesh->Bind();
                            lastMesh = command.mesh.get();
                        }

                        defaultShader.setInt("u_InstanceOffset", static_cast<int>(batch.instanceOffset));
                        const auto [count, offset] = indexRange(command);
                        glDrawElementsInstanced(
                            GL_TRIANGLES,
                            count,
                            GL_UNSIGNED_INT,
                            reinterpret_cast<const void*>(static_cast<uintptr_t>(offset) * sizeof(unsigned int)),
                            static_cast<GLsizei>(batch.instanceCount)
                        );
                        frame.stats.RecordDraw(count, batch.instanceCount);
                    }

                    if (samplerBound)
                        glBindSampler(0, 0);
                    defaultShader.setInt("u_UseInstancing", 0);
                }

                if (s_CustomCasters.empty())
                    return;

                activeCasters = &s_CustomCasters;
                checkVisibility = false;
            }
        }

        Shader* bound = nullptr;
        uintptr_t lastMaterialKey = 0;
        uintptr_t lastMeshKey = 0;
        uint32_t lastSkeletonKey = 0;
        GLint locModel = -1, locFade = -1, locBillboard = -1, boneLoc = -1;
        int lastTransparencyMode = -1;
        int lastUseAlbedo = -1;
        int lastBillboard = -1;
        float lastFade = -1.0f;
        bool samplerBound = false;

        for (const ShadowCaster& item : *activeCasters)
        {
            const auto& command = commands[item.index];
            if (checkVisibility && !isVisible(command)) continue;

            Shader* shader = item.shader ? item.shader : &defaultShader;
            if (shader != bound)
            {
                shader->use();
                bindPass(*shader);

                locModel = shader->GetUniformLocation("model");
                locFade = shader->GetUniformLocation("u_VisibilityFade");
                if constexpr (!Skeletal)
                    locBillboard = shader->GetUniformLocation("billboardMode");
                if constexpr (Skeletal)
                    boneLoc = glGetUniformLocation(shader->ID, "u_BoneMatrices");

                bound = shader;
                lastMaterialKey = 0;
                lastSkeletonKey = 0;
                lastTransparencyMode = -1;
                lastUseAlbedo = -1;
                lastBillboard = -1;
                lastFade = -1.0f;
            }

            const GPUMaterial& mat = *command.material;

            if (item.materialKey != lastMaterialKey)
            {
                if (samplerBound)
                {
                    glBindSampler(0, 0);
                    samplerBound = false;
                }

                if (item.custom)
                    MaterialBinder::BindCustomUniforms(*shader, mat, 18, 18, false);

                setCull((item.custom && item.custom->renderModes.hasCullMode)
                    ? item.custom->renderModes.cullMode
                    : mat.data.cullMode);

                if constexpr (!Skeletal)
                {
                    int bbMode = static_cast<int>(mat.data.billboardMode);
                    if (bbMode != lastBillboard)
                    {
                        if (locBillboard != -1) glUniform1i(locBillboard, bbMode);
                        lastBillboard = bbMode;
                    }
                }

                samplerBound = BindShadowMaterial(*shader, mat, lastTransparencyMode, lastUseAlbedo);
                lastMaterialKey = item.materialKey;
            }

            if (locModel != -1)
                glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(command.worldMatrix));
            if (command.visibilityFade != lastFade)
            {
                if (locFade != -1) glUniform1f(locFade, command.visibilityFade);
                lastFade = command.visibilityFade;
            }

            if constexpr (Skeletal)
            {
                if (boneLoc != -1 && command.boneMatrices && command.boneCount > 0 && item.skeletonKey != lastSkeletonKey)
                {
                    GLsizei uploadCount = static_cast<GLsizei>(std::min<size_t>(command.boneCount, MAX_BONES));
                    glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE, glm::value_ptr(command.boneMatrices[0]));
                    lastSkeletonKey = item.skeletonKey;
                }
            }

            if (item.meshKey != lastMeshKey)
            {
                command.mesh->Bind();
                lastMeshKey = item.meshKey;
            }

            if constexpr (Skeletal)
            {
                glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);
                frame.stats.RecordDraw(command.mesh->indexCount);
            }
            else
            {
                const auto [count, offset] = indexRange(command);
                glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT,
                    reinterpret_cast<const void*>(static_cast<uintptr_t>(offset) * sizeof(unsigned int)));
                frame.stats.RecordDraw(count);
            }
        }

        if (samplerBound)
            glBindSampler(0, 0);
    }
}

void ShadowPass::InvalidateCache()
{
    m_NearDepthValid = false;
    m_NearKey.clear();
    m_CachedDirectionalShadow = {};
    for (auto& s : m_CachedPointShadows)
        s = {};
    for (auto& s : m_CachedSpotShadows)
        s = {};
}

void ShadowPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    InitDirectionalShadowMap();
    InitPointShadowMap();
    InitSpotShadowMap();

    frame.registry.Register(RenderTargetID::DirectionalShadowMap, { RenderResourceType::Texture, o_DirectionalShadowMap });
    frame.registry.Register(RenderTargetID::PointShadowMap, { RenderResourceType::Texture, o_PointShadowMap });
    frame.registry.Register(RenderTargetID::SpotShadowMap, { RenderResourceType::Texture, o_SpotShadowMap });
}

void ShadowPass::InitDirectionalShadowMap()
{
    glGenFramebuffers(1, &dirShadowFBO);

    glGenTextures(1, &o_DirectionalShadowMap);
    glBindTexture(GL_TEXTURE_2D_ARRAY, o_DirectionalShadowMap);
    glTexImage3D(
        GL_TEXTURE_2D_ARRAY,
        0,
        GL_DEPTH_COMPONENT24,
        m_CurrentShadowResolution,
        m_CurrentShadowResolution,
        NUM_SHADOW_CASCADES,
        0,
        GL_DEPTH_COMPONENT,
        GL_FLOAT,
        nullptr
    );

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, dirShadowFBO);
    for (int cascade = 0; cascade < NUM_SHADOW_CASCADES; ++cascade) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_DirectionalShadowMap, 0, cascade);
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_DirectionalShadowMap, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        LOG_ERROR("Directional shadow framebuffer not complete! Status: {:#x}", status);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowPass::InitPointShadowMap()
{
    glGenFramebuffers(1, &pointFBO);

    glGenTextures(1, &o_PointShadowMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, o_PointShadowMap);
    glTexImage3D(
        GL_TEXTURE_CUBE_MAP_ARRAY,
        0,
        GL_DEPTH_COMPONENT24,
        m_CurrentPointShadowResolution,
        m_CurrentPointShadowResolution,
        6 * MaxPointLights,
        0,
        GL_DEPTH_COMPONENT,
        GL_FLOAT,
        nullptr
    );

    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glBindFramebuffer(GL_FRAMEBUFFER, pointFBO);
    for (int layer = 0; layer < 6 * MaxPointLights; ++layer) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_PointShadowMap, 0, layer);
        glClear(GL_DEPTH_BUFFER_BIT);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            LOG_ERROR("Point shadow framebuffer layer {} not complete!", layer);
        }
    }
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowPass::InitSpotShadowMap()
{
    glGenFramebuffers(1, &spotFBO);

    glGenTextures(1, &o_SpotShadowMap);
    glBindTexture(GL_TEXTURE_2D_ARRAY, o_SpotShadowMap);
    glTexImage3D(
        GL_TEXTURE_2D_ARRAY,
        0,
        GL_DEPTH_COMPONENT24,
        m_CurrentSpotShadowResolution,
        m_CurrentSpotShadowResolution,
        MaxSpotLights,
        0,
        GL_DEPTH_COMPONENT,
        GL_FLOAT,
        nullptr
    );

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, spotFBO);
    for (int layer = 0; layer < MaxSpotLights; ++layer) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_SpotShadowMap, 0, layer);
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        LOG_ERROR("Spot shadow framebuffer not complete! Status: {:#x}", status);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowPass::RenderDirectionalShadowMap(const RenderContext& ctx, RenderFrame& frame)
{
    auto& commands = frame.shadowOpaqueCommands;
    auto& skeletalCommands = frame.shadowSkeletalOpaqueCommands;

    if (!ctx.directionalLight || !ctx.directionalLight->castShadows)
    {
        m_NearDepthValid = false;
        return;
    }

    const auto light = ctx.directionalLight;
    if (light->staticShadow || light->shadowDirty) m_NearDepthValid = false;
    const int activeCascades = std::clamp(light->cascadeCount, 1, NUM_SHADOW_CASCADES);

    bool globalSame = false;
    if (light->staticShadow)
    {
        globalSame = m_CachedDirectionalShadow.valid &&
            !light->shadowDirty &&
            m_CachedDirectionalShadow.lightID == light->lightID &&
            m_CachedDirectionalShadow.direction == light->direction &&
            m_CachedDirectionalShadow.shadowBias == light->shadowBias &&
            m_CachedDirectionalShadow.normalBias == light->normalBias &&
            m_CachedDirectionalShadow.reverseCullFace == light->reverseCullFace;
    }

    bool cascadeDirty[NUM_SHADOW_CASCADES]{};
    bool anyDirty = false;
    for (int i = 0; i < activeCascades; ++i)
    {
        if (light->staticShadow)
            cascadeDirty[i] = !globalSame || (m_CachedDirectionalShadow.cascadeMatrices[i] != light->cascadeMatrices[i]);
        else
            cascadeDirty[i] = !m_CachedDirectionalShadow.valid || light->cascadeNeedsUpdate[i];
        anyDirty = anyDirty || cascadeDirty[i];
    }
    if (!anyDirty) return;

    EnsureDirSpotCasters(frame);

    glBindFramebuffer(GL_FRAMEBUFFER, dirShadowFBO);
    glViewport(0, 0, m_CurrentShadowResolution, m_CurrentShadowResolution);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_SCISSOR_TEST);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);
    glEnable(GL_DEPTH_CLAMP);

    const bool reverseCull = light->reverseCullFace;

    auto ApplyCull = [&](CullMode mode) {
        if (mode == CullMode::Disabled) {
            glDisable(GL_CULL_FACE);
        }
        else {
            glEnable(GL_CULL_FACE);
            if (reverseCull)
                glCullFace(mode == CullMode::Back ? GL_FRONT : GL_BACK);
            else
                glCullFace(mode == CullMode::Back ? GL_BACK : GL_FRONT);
        }
        };

    Shader& shadowShader = ShaderManager::Get("DirectionalShadow");
    Shader& skeletalShadowShader = ShaderManager::Get("DirectionalShadow_Skeletal");
    const float currentTime = static_cast<float>(Time::GetCurrentTime());

    for (int cascade = 0; cascade < activeCascades; ++cascade)
    {
        if (!cascadeDirty[cascade]) continue;
        const std::string scopeName = "Shadow / Cascade " + std::to_string(cascade);
        RV_PROFILE_GPU(scopeName.c_str());

        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_DirectionalShadowMap, 0, cascade);

        const glm::mat4& cascadeMatrix = light->cascadeMatrices[cascade];
        Frustum cascadeFrustum;
        cascadeFrustum.Update(cascadeMatrix);

        auto bindPass = [&](Shader& s) {
            s.setMat4("lightSpaceMatrix", cascadeMatrix);
            s.setFloat("u_Time", currentTime);
            };
        auto isVisible = [&](const auto& command) {
            const auto& aabb = command.worldAABB;
            return !aabb.IsValid() || cascadeFrustum.Intersects(aabb);
            };

        glm::vec3 morphOrigin = ctx.camera ? ctx.camera->Position : glm::vec3(0.0f);
        const bool split = cascade == 0 && !light->staticShadow;
        static std::vector<ShadowCaster> fixed, dynamic;
        bool restore = false, capture = false;
        const int side = static_cast<int>(m_CurrentShadowResolution);
        glm::ivec2 shift(0);
        if (split)
        {
            // New strips and retained pixels must use identical CDLOD morph and tree LOD inputs.
            const glm::vec3 travel = morphOrigin - m_NearLodOrigin;
            if (!m_NearDepthValid || glm::dot(travel, travel) > 4.0f)
                m_NearLodOrigin = morphOrigin;
            morphOrigin = m_NearLodOrigin;
            fixed.clear();
            dynamic.clear();
            // Compare exact inputs, including the camera-dependent terrain morph and mesh LOD.
            auto& key = m_NearScratch;
            key.clear();
            auto add = [&](const auto& v) {
                key.append(reinterpret_cast<const char*>(&v), sizeof(v));
            };
            add(light->lightID);
            // XY translation can scroll. Rotation, scale and Z must match exactly.
            add(cascadeMatrix[0]);
            add(cascadeMatrix[1]);
            add(cascadeMatrix[2]);
            add(cascadeMatrix[3].z);
            add(cascadeMatrix[3].w);
            add(reverseCull);
            add(shadowShader.ID);
            for (const auto& item : g_DirSpotStatic)
            {
                const auto& cmd = commands[item.index];
                if (!isVisible(cmd)) continue;
                const auto& mat = *cmd.material;
                if (item.shader || mat.data.billboardMode != BillboardMode::Disabled ||
                    mat.data.transparencyMode != TransparencyMode::Opaque)
                {
                    dynamic.push_back(item);
                    continue;
                }
                fixed.push_back(item);
                add(cmd.entityId);
                add(cmd.worldMatrix);
                add(cmd.mesh->VAO.getID());
                add(cmd.indexOffset);
                add(cmd.indexCount);
                add(mat.data.cullMode);
            }
            add(fixed.size());
            bool hasStatic = !fixed.empty();
            bool ready = true;
            for (const auto& cmd : frame.terrainCommands)
            {
                if (!cmd.asset || !cmd.terrain || !cmd.transform || !cmd.terrain->castShadows) continue;
                auto* gpu = TerrainCache::Get().PrepareTerrain(cmd.asset);
                if (!gpu) { ready = false; break; }
                hasStatic = true;
                add(morphOrigin);
                add(cmd.entityId);
                add(cmd.transform->GetWorldMatrix());
                add(cmd.asset->GetUUID());
                add(cmd.asset->GetWorldWidth());
                add(cmd.asset->GetWorldLength());
                add(cmd.asset->GetMaxHeight());
                add(gpu->heightTex);
                add(gpu->holeTex);
                add(ShaderManager::Get(cmd.asset->HasAnyHoles()
                    ? "TerrainDirectionalShadow" : "TerrainDirectionalShadow_EarlyZ").ID);
                add(gpu->uploadedHeightRevision);
                add(gpu->uploadedHoleRevision);
                add(cmd.terrain->lodDistanceMultiplier);
                add(cmd.terrain->maxLODLevels);
                add(cmd.terrain->drawTrees);
                add(cmd.terrain->propShadowMaxCascade);
                if (!cmd.terrain->drawTrees) continue;
                add(ShaderManager::Get("TreeInstancedShadow").ID);
                add(ShaderManager::Get("TreeInstancedShadowOpaque").ID);
                add(gpu->uploadedTreeRevision);
                add(gpu->uploadedTreeSourceRevision);
                for (const auto& proto : gpu->treeProtoCache)
                {
                    add(proto.valid);
                    add(proto.parts.size());
                    for (const auto& part : proto.parts)
                    {
                        add(part.castShadows);
                        add(part.localTransform);
                        add(part.gpuMesh ? part.gpuMesh->VAO.getID() : 0u);
                        const auto& mat = part.materialInstance;
                        if (!mat) { add(false); continue; }
                        add(true);
                        add(mat.get());
                        add(mat->GetRevision());
                        add(mat->GetCullMode());
                        add(mat->GetTransparencyMode());
                        if (mat->GetTransparencyMode() != TransparencyMode::Opaque)
                        {
                            add(mat->GetAlphaCutoff());
                            add(mat->GetAlbedoColor().a);
                            add(mat->GetUVScale());
                            add(mat->GetUVOffset());
                            add(mat->GetSampler().GetID());
                            auto tex = mat->GetAlbedoTexture();
                            add(mat->UsesAlbedoMap() && tex && tex->IsValid()
                                ? Renderer::GetResourceManager().GetOrUploadTexture(tex).GetID() : 0u);
                        }
                    }
                }
            }
            if (ready && hasStatic && m_NearDepthValid && key == m_NearKey)
            {
                const glm::vec2 delta = glm::vec2(cascadeMatrix[3] - m_NearMatrix[3]) * (0.5f * side);
                const glm::vec2 pixels = glm::round(delta);
                if (glm::all(glm::lessThanEqual(glm::abs(delta - pixels), glm::vec2(0.01f))) &&
                    glm::all(glm::lessThan(glm::abs(pixels), glm::vec2(0.5f * side))))
                {
                    shift = glm::ivec2(pixels);
                    restore = true;
                }
            }
            capture = ready && hasStatic && (!restore || shift != glm::ivec2(0));
            m_NearDepthValid = restore;
            m_NearKey.swap(key);
        }
        if (restore)
        {
            RV_PROFILE_GPU("Shadow / Near cache restore");
            glCopyImageSubData(m_NearStaticDepth, GL_TEXTURE_2D, 0,
                std::max(-shift.x, 0), std::max(-shift.y, 0), 0,
                o_DirectionalShadowMap, GL_TEXTURE_2D_ARRAY, 0,
                std::max(shift.x, 0), std::max(shift.y, 0), cascade,
                side - std::abs(shift.x), side - std::abs(shift.y), 1);
        }
        auto drawStaticRegion = [&]() {
            glClear(GL_DEPTH_BUFFER_BIT);
            DrawShadowCasters<false>(frame, commands, split ? fixed : g_DirSpotStatic,
                shadowShader, reverseCull, true, bindPass, isVisible, !light->staticShadow);
            if (frame.terrainCommands.empty()) return;
            Shader* activeTerrainShader = nullptr;
            glDisable(GL_CULL_FACE);

            std::vector<TerrainCDLODInstance> instances;
            instances.reserve(256);

            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform || !command.terrain->castShadows)
                    continue;
                if (command.worldAABB.IsValid() && !cascadeFrustum.Intersects(command.worldAABB))
                    continue;

                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;

                TerrainCache::Get().SelectCDLODNodes(
                    *gpu,
                    *command.asset,
                    command.transform->GetWorldMatrix(),
                    morphOrigin,
                    &cascadeFrustum,
                    command.terrain->lodDistanceMultiplier,
                    command.terrain->maxLODLevels,
                    instances
                );
                if (instances.empty())
                    continue;

                Shader& terrainShadowShader = ShaderManager::Get(command.asset->HasAnyHoles()
                    ? "TerrainDirectionalShadow" : "TerrainDirectionalShadow_EarlyZ");
                if (activeTerrainShader != &terrainShadowShader)
                {
                    terrainShadowShader.use();
                    terrainShadowShader.setMat4("lightSpaceMatrix", cascadeMatrix);
                    activeTerrainShader = &terrainShadowShader;
                }
                TerrainCache::Get().BindTerrainUniformsAndTextures(
                    terrainShadowShader,
                    *gpu,
                    *command.asset,
                    *command.transform,
                    *command.terrain,
                    morphOrigin,
                    false
                );
                TerrainCache::Get().DrawInstancedPatches(instances);
                TerrainCache::UnbindTerrainTextures(false);
            }

            ApplyCull(CullMode::Back);

            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform || !command.terrain->castShadows)
                    continue;
                if (!command.terrain->drawTrees || cascade > command.terrain->propShadowMaxCascade)
                    continue;

                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;

                TerrainCache::Get().RenderTreesDirectionalOrSpotShadow(
                    *gpu, *command.asset, *command.transform, *command.terrain,
                    morphOrigin, cascadeFrustum, cascadeMatrix, reverseCull);
            }
        };
        if (!restore)
            drawStaticRegion();
        else if (shift != glm::ivec2(0))
        {
            RV_PROFILE_GPU("Shadow / Near cache strips");
            glEnable(GL_SCISSOR_TEST);
            auto drawStrip = [&](int x, int y, int w, int h) {
                if (w == 0 || h == 0) return;
                glScissor(x, y, w, h);
                // Crop only the culling volume. Rasterization stays on the original texel grid.
                glm::mat4 crop(1.0f);
                crop[0][0] = float(side) / w;
                crop[1][1] = float(side) / h;
                crop[3][0] = float(side - 2 * x - w) / w;
                crop[3][1] = float(side - 2 * y - h) / h;
                cascadeFrustum.Update(crop * cascadeMatrix);
                drawStaticRegion();
            };
            const int width = std::abs(shift.x), height = std::abs(shift.y);
            drawStrip(shift.x > 0 ? 0 : side - width, 0, width, side);
            drawStrip(std::max(shift.x, 0), shift.y > 0 ? 0 : side - height, side - width, height);
            glDisable(GL_SCISSOR_TEST);
            cascadeFrustum.Update(cascadeMatrix);
        }
        if (capture)
        {
            RV_PROFILE_GPU("Shadow / Near cache capture");
            if (!m_NearStaticDepth)
            {
                glCreateTextures(GL_TEXTURE_2D, 1, &m_NearStaticDepth);
                glTextureStorage2D(m_NearStaticDepth, 1, GL_DEPTH_COMPONENT24,
                    m_CurrentShadowResolution, m_CurrentShadowResolution);
            }
            glCopyImageSubData(o_DirectionalShadowMap, GL_TEXTURE_2D_ARRAY, 0, 0, 0, cascade,
                m_NearStaticDepth, GL_TEXTURE_2D, 0, 0, 0, 0,
                m_CurrentShadowResolution, m_CurrentShadowResolution, 1);
            m_NearMatrix = cascadeMatrix;
            m_NearDepthValid = true;
        }
        if (split)
            DrawShadowCasters<false>(frame, commands, dynamic, shadowShader, reverseCull, true, bindPass, isVisible, true);
        if (!light->staticShadow)
            DrawShadowCasters<true>(frame, skeletalCommands, g_DirSpotSkeletal, skeletalShadowShader, reverseCull, false, bindPass, isVisible);
        for (const auto& command : frame.terrainCommands)
        {
            if (!command.asset || !command.terrain || !command.transform || !command.terrain->castShadows ||
                !command.terrain->drawGrass || cascade > command.terrain->foliageShadowMaxCascade) continue;
            if (auto* gpu = TerrainCache::Get().PrepareTerrain(command.asset))
                TerrainCache::Get().RenderGrassDirectionalShadow(*gpu, *command.asset, *command.terrain, cascadeMatrix);
        }
    }

    m_CachedDirectionalShadow.valid = true;
    m_CachedDirectionalShadow.lightID = light->lightID;
    m_CachedDirectionalShadow.direction = light->direction;
    m_CachedDirectionalShadow.shadowBias = light->shadowBias;
    m_CachedDirectionalShadow.normalBias = light->normalBias;
    m_CachedDirectionalShadow.reverseCullFace = light->reverseCullFace;
    for (int i = 0; i < NUM_SHADOW_CASCADES; ++i)
    {
        m_CachedDirectionalShadow.cascadeMatrices[i] = light->cascadeMatrices[i];
    }

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_DEPTH_CLAMP);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowPass::RenderPointShadowMap(const RenderContext& ctx, RenderFrame& frame)
{
    auto& commands = frame.shadowOpaqueCommands;
    auto& skeletalCommands = frame.shadowSkeletalOpaqueCommands;

    bool anyNeedsRender = false;
    for (const auto& light : ctx.pointLights)
    {
        if (!light.castShadows || light.shadowIndex < 0 || light.shadowIndex >= MaxPointLights)
            continue;
        if (!light.staticShadow)
        {
            anyNeedsRender = true;
            break;
        }
        const auto& cached = m_CachedPointShadows[light.shadowIndex];
        if (!cached.valid || light.shadowDirty ||
            cached.lightID != light.lightID ||
            cached.position != light.position ||
            cached.radius != light.radius ||
            cached.shadowBias != light.shadowBias ||
            cached.reverseCullFace != light.reverseCullFace)
        {
            anyNeedsRender = true;
            break;
        }
    }
    if (!anyNeedsRender) return;

    EnsurePointCasters(frame);

    glBindFramebuffer(GL_FRAMEBUFFER, pointFBO);
    glViewport(0, 0, m_CurrentPointShadowResolution, m_CurrentPointShadowResolution);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_SCISSOR_TEST);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);

    Shader& pointShadowShader = ShaderManager::Get("PointShadow");
    Shader& skeletalPointShadowShader = ShaderManager::Get("PointShadow_Skeletal");
    const float currentTime = static_cast<float>(Time::GetCurrentTime());

    for (auto& light : ctx.pointLights)
    {
        if (!light.castShadows) continue;
        int shadowIdx = light.shadowIndex;
        if (shadowIdx < 0 || shadowIdx >= MaxPointLights) continue;

        bool isDirty = true;
        if (light.staticShadow)
        {
            const auto& cached = m_CachedPointShadows[shadowIdx];
            if (cached.valid &&
                !light.shadowDirty &&
                cached.lightID == light.lightID &&
                cached.position == light.position &&
                cached.radius == light.radius &&
                cached.shadowBias == light.shadowBias &&
                cached.reverseCullFace == light.reverseCullFace)
            {
                isDirty = false;
            }
        }

        if (!isDirty) continue;

        glm::vec3 lightPos = light.position;
        float lightRadiusSq = light.radius * light.radius;

        float near_plane = 0.05f;
        float far_plane = light.radius;
        glm::mat4 shadowProj = glm::perspective(glm::radians(90.0f), 1.0f, near_plane, far_plane);
        std::array<glm::mat4, 6> shadowTransforms;
        shadowTransforms[0] = shadowProj * glm::lookAt(lightPos, lightPos + glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f));
        shadowTransforms[1] = shadowProj * glm::lookAt(lightPos, lightPos + glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f));
        shadowTransforms[2] = shadowProj * glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        shadowTransforms[3] = shadowProj * glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
        shadowTransforms[4] = shadowProj * glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f));
        shadowTransforms[5] = shadowProj * glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, -1.0f, 0.0f));

        int baseLayer = light.shadowIndex * 6;

        auto withinRadius = [&](const auto& command) {
            const auto& aabb = command.worldAABB;
            if (!aabb.IsValid()) return true;
            glm::vec3 closest = glm::clamp(lightPos, aabb.min, aabb.max);
            glm::vec3 d = lightPos - closest;
            return glm::dot(d, d) <= lightRadiusSq;
            };

        g_LightStatic.clear();
        for (const ShadowCaster& c : g_PointStatic)
            if (withinRadius(commands[c.index]))
                g_LightStatic.push_back(c);

        g_LightSkeletal.clear();
        if (!light.staticShadow)
        {
            for (const ShadowCaster& c : g_PointSkeletal)
                if (withinRadius(skeletalCommands[c.index]))
                    g_LightSkeletal.push_back(c);
        }

        for (unsigned int face = 0; face < 6; ++face)
        {
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_PointShadowMap, 0, baseLayer + face);
            glClear(GL_DEPTH_BUFFER_BIT);

            Frustum faceFrustum;
            faceFrustum.Update(shadowTransforms[face]);

            auto bindPass = [&](Shader& s) {
                s.setFloat("far_plane", far_plane);
                s.setVec3("lightPos", lightPos);
                s.setInt("baseLayer", baseLayer);
                s.setInt("currentFace", static_cast<int>(face));
                s.setMat4("shadowMatrix", shadowTransforms[face]);
                s.setFloat("u_Time", currentTime);
                };
            auto isVisible = [&](const auto& command) {
                const auto& aabb = command.worldAABB;
                return !aabb.IsValid() || faceFrustum.Intersects(aabb);
                };

            DrawShadowCasters<false>(frame, commands, g_LightStatic, pointShadowShader, light.reverseCullFace, true, bindPass, isVisible);

            if (!light.staticShadow)
                DrawShadowCasters<true>(frame, skeletalCommands, g_LightSkeletal, skeletalPointShadowShader, light.reverseCullFace, false, bindPass, isVisible);

            if (!frame.terrainCommands.empty())
            {
                Shader& terrainPtShader = ShaderManager::Get("TerrainPointShadow");
                terrainPtShader.use();
                terrainPtShader.setFloat("far_plane", far_plane);
                terrainPtShader.setVec3("lightPos", lightPos);
                terrainPtShader.setInt("baseLayer", baseLayer);
                terrainPtShader.setInt("currentFace", static_cast<int>(face));
                terrainPtShader.setMat4("shadowMatrix", shadowTransforms[face]);

                glEnable(GL_CULL_FACE);
                glCullFace(light.reverseCullFace ? GL_FRONT : GL_BACK);

                std::vector<TerrainCDLODInstance> instances;
                instances.reserve(128);

                for (const auto& command : frame.terrainCommands)
                {
                    if (!command.asset || !command.terrain || !command.transform || !command.terrain->castShadows)
                        continue;
                    if (command.worldAABB.IsValid())
                    {
                        glm::vec3 closest = glm::clamp(lightPos, command.worldAABB.min, command.worldAABB.max);
                        glm::vec3 d = lightPos - closest;
                        if (glm::dot(d, d) > lightRadiusSq) continue;
                        if (!faceFrustum.Intersects(command.worldAABB)) continue;
                    }

                    TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                    if (!gpu)
                        continue;

                    TerrainCache::Get().SelectCDLODNodes(
                        *gpu,
                        *command.asset,
                        command.transform->GetWorldMatrix(),
                        lightPos,
                        &faceFrustum,
                        command.terrain->lodDistanceMultiplier,
                        command.terrain->maxLODLevels,
                        instances
                    );
                    if (instances.empty())
                        continue;

                    TerrainCache::Get().BindTerrainUniformsAndTextures(
                        terrainPtShader,
                        *gpu,
                        *command.asset,
                        *command.transform,
                        *command.terrain,
                        lightPos,
                        false
                    );
                    TerrainCache::Get().DrawInstancedPatches(instances);
                    TerrainCache::UnbindTerrainTextures(false);
                }

                for (const auto& command : frame.terrainCommands)
                {
                    if (!command.asset || !command.terrain || !command.transform || !command.terrain->castShadows)
                        continue;
                    if (command.worldAABB.IsValid())
                    {
                        glm::vec3 closest = glm::clamp(lightPos, command.worldAABB.min, command.worldAABB.max);
                        glm::vec3 d = lightPos - closest;
                        if (glm::dot(d, d) > lightRadiusSq) continue;
                        if (!faceFrustum.Intersects(command.worldAABB)) continue;
                    }

                    TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                    if (!gpu)
                        continue;

                    TerrainCache::Get().RenderTreesPointShadow(
                        *gpu,
                        *command.asset,
                        *command.transform,
                        *command.terrain,
                        lightPos,
                        faceFrustum,
                        shadowTransforms[face],
                        baseLayer,
                        static_cast<int>(face),
                        far_plane,
                        light.reverseCullFace
                    );
                }
            }
        }

        if (light.staticShadow)
        {
            m_CachedPointShadows[shadowIdx] = {
                true,
                light.lightID,
                light.position,
                light.radius,
                light.shadowBias,
                light.reverseCullFace
            };
        }
        else
        {
            m_CachedPointShadows[shadowIdx] = {};
        }
    }

    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);
}

void ShadowPass::RenderSpotShadowMap(const RenderContext& ctx, RenderFrame& frame)
{
    if (ctx.spotLights.empty()) return;
    auto& commands = frame.shadowOpaqueCommands;
    auto& skeletalCommands = frame.shadowSkeletalOpaqueCommands;

    bool anyNeedsRender = false;
    for (const auto& light : ctx.spotLights)
    {
        if (!light.castShadows || light.shadowIndex < 0 || light.shadowIndex >= MaxSpotLights)
            continue;
        if (!light.staticShadow)
        {
            anyNeedsRender = true;
            break;
        }
        const auto& cached = m_CachedSpotShadows[light.shadowIndex];
        if (!cached.valid || light.shadowDirty ||
            cached.lightID != light.lightID ||
            cached.position != light.position ||
            cached.direction != light.direction ||
            cached.radius != light.radius ||
            cached.innerCutoff != light.innerCutoff ||
            cached.outerCutoff != light.outerCutoff ||
            cached.shadowBias != light.shadowBias ||
            cached.reverseCullFace != light.reverseCullFace ||
            cached.lightSpaceMatrix != light.lightSpaceMatrix)
        {
            anyNeedsRender = true;
            break;
        }
    }
    if (!anyNeedsRender) return;

    EnsureDirSpotCasters(frame);

    glBindFramebuffer(GL_FRAMEBUFFER, spotFBO);
    glViewport(0, 0, m_CurrentSpotShadowResolution, m_CurrentSpotShadowResolution);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_SCISSOR_TEST);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);

    Shader& shadowShader = ShaderManager::Get("DirectionalShadow");
    Shader& skeletalShadowShader = ShaderManager::Get("DirectionalShadow_Skeletal");
    const float currentTime = static_cast<float>(Time::GetCurrentTime());

    for (const auto& light : ctx.spotLights)
    {
        if (!light.castShadows || light.shadowIndex < 0 || light.shadowIndex >= MaxSpotLights)
            continue;

        int shadowIdx = light.shadowIndex;
        bool isDirty = true;
        if (light.staticShadow)
        {
            const auto& cached = m_CachedSpotShadows[shadowIdx];
            if (cached.valid &&
                !light.shadowDirty &&
                cached.lightID == light.lightID &&
                cached.position == light.position &&
                cached.direction == light.direction &&
                cached.radius == light.radius &&
                cached.innerCutoff == light.innerCutoff &&
                cached.outerCutoff == light.outerCutoff &&
                cached.shadowBias == light.shadowBias &&
                cached.reverseCullFace == light.reverseCullFace &&
                cached.lightSpaceMatrix == light.lightSpaceMatrix)
            {
                isDirty = false;
            }
        }

        if (!isDirty) continue;

        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_SpotShadowMap, 0, light.shadowIndex);
        glClear(GL_DEPTH_BUFFER_BIT);

        const bool reverseCull = light.reverseCullFace;
        auto ApplyCull = [&](CullMode mode) {
            if (mode == CullMode::Disabled) {
                glDisable(GL_CULL_FACE);
            }
            else {
                glEnable(GL_CULL_FACE);
                if (reverseCull)
                    glCullFace(mode == CullMode::Back ? GL_FRONT : GL_BACK);
                else
                    glCullFace(mode == CullMode::Back ? GL_BACK : GL_FRONT);
            }
            };

        const glm::mat4& lightSpace = light.lightSpaceMatrix;
        const float radiusSq = light.radius * light.radius;

        Frustum spotFrustum;
        spotFrustum.Update(lightSpace);

        auto bindPass = [&](Shader& s) {
            s.setMat4("lightSpaceMatrix", lightSpace);
            s.setFloat("u_Time", currentTime);
            };
        auto isVisible = [&](const auto& command) {
            const auto& aabb = command.worldAABB;
            if (!aabb.IsValid()) return true;
            glm::vec3 closest = glm::clamp(light.position, aabb.min, aabb.max);
            glm::vec3 d = light.position - closest;
            if (glm::dot(d, d) > radiusSq) return false;
            return spotFrustum.Intersects(aabb);
            };

        DrawShadowCasters<false>(frame, commands, g_DirSpotStatic, shadowShader, reverseCull, true, bindPass, isVisible);

        if (!light.staticShadow)
            DrawShadowCasters<true>(frame, skeletalCommands, g_DirSpotSkeletal, skeletalShadowShader, reverseCull, false, bindPass, isVisible);

        if (!frame.terrainCommands.empty())
        {
            Shader* activeTerrainShader = nullptr;
            glDisable(GL_CULL_FACE);

            std::vector<TerrainCDLODInstance> instances;
            instances.reserve(128);

            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform || !command.terrain->castShadows)
                    continue;
                if (command.worldAABB.IsValid())
                {
                    glm::vec3 closest = glm::clamp(light.position, command.worldAABB.min, command.worldAABB.max);
                    glm::vec3 d = light.position - closest;
                    if (glm::dot(d, d) > radiusSq) continue;
                    if (!spotFrustum.Intersects(command.worldAABB)) continue;
                }

                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;

                TerrainCache::Get().SelectCDLODNodes(
                    *gpu,
                    *command.asset,
                    command.transform->GetWorldMatrix(),
                    light.position,
                    &spotFrustum,
                    command.terrain->lodDistanceMultiplier,
                    command.terrain->maxLODLevels,
                    instances
                );
                if (instances.empty())
                    continue;

                Shader& terrainSpotShader = ShaderManager::Get(command.asset->HasAnyHoles()
                    ? "TerrainDirectionalShadow" : "TerrainDirectionalShadow_EarlyZ");
                if (activeTerrainShader != &terrainSpotShader)
                {
                    terrainSpotShader.use();
                    terrainSpotShader.setMat4("lightSpaceMatrix", lightSpace);
                    activeTerrainShader = &terrainSpotShader;
                }
                TerrainCache::Get().BindTerrainUniformsAndTextures(
                    terrainSpotShader,
                    *gpu,
                    *command.asset,
                    *command.transform,
                    *command.terrain,
                    light.position,
                    false
                );
                TerrainCache::Get().DrawInstancedPatches(instances);
                TerrainCache::UnbindTerrainTextures(false);
            }

            ApplyCull(CullMode::Back);

            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform || !command.terrain->castShadows)
                    continue;
                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;

                TerrainCache::Get().RenderTreesDirectionalOrSpotShadow(
                    *gpu,
                    *command.asset,
                    *command.transform,
                    *command.terrain,
                    light.position,
                    spotFrustum,
                    lightSpace,
                    light.reverseCullFace
                );
            }
        }

        if (light.staticShadow)
        {
            m_CachedSpotShadows[shadowIdx] = {
                true,
                light.lightID,
                light.position,
                light.direction,
                light.radius,
                light.innerCutoff,
                light.outerCutoff,
                light.shadowBias,
                light.reverseCullFace,
                light.lightSpaceMatrix
            };
        }
        else
        {
            m_CachedSpotShadows[shadowIdx] = {};
        }
    }

    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);
}

void ShadowPass::RecreateDirectionalShadowMap(uint32_t resolution, RenderFrame& frame)
{
    glDeleteTextures(1, &m_NearStaticDepth);
    m_NearStaticDepth = 0;
    m_NearDepthValid = false;
    m_CurrentShadowResolution = resolution;
    m_CachedDirectionalShadow = {};

    if (o_DirectionalShadowMap != 0)
        glDeleteTextures(1, &o_DirectionalShadowMap);
    if (dirShadowFBO != 0)
        glDeleteFramebuffers(1, &dirShadowFBO);

    InitDirectionalShadowMap();
    frame.registry.Register(RenderTargetID::DirectionalShadowMap, { RenderResourceType::Texture, o_DirectionalShadowMap });
}

void ShadowPass::RecreatePointShadowMap(uint32_t resolution, RenderFrame& frame)
{
    m_CurrentPointShadowResolution = resolution;
    for (auto& cached : m_CachedPointShadows)
        cached = {};

    if (o_PointShadowMap != 0)
        glDeleteTextures(1, &o_PointShadowMap);
    if (pointFBO != 0)
        glDeleteFramebuffers(1, &pointFBO);

    InitPointShadowMap();
    frame.registry.Register(RenderTargetID::PointShadowMap, { RenderResourceType::Texture, o_PointShadowMap });
}

void ShadowPass::RecreateSpotShadowMap(uint32_t resolution, RenderFrame& frame)
{
    m_CurrentSpotShadowResolution = resolution;
    for (auto& cached : m_CachedSpotShadows)
        cached = {};

    if (o_SpotShadowMap != 0)
        glDeleteTextures(1, &o_SpotShadowMap);
    if (spotFBO != 0)
        glDeleteFramebuffers(1, &spotFBO);

    InitSpotShadowMap();
    frame.registry.Register(RenderTargetID::SpotShadowMap, { RenderResourceType::Texture, o_SpotShadowMap });
}

void ShadowPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    g_DirSpotBuilt = false;
    g_PointBuilt = false;

    uint64_t sceneId = ctx.scene ? ctx.scene->GetInstanceId() : 0;
    if (ctx.scene != m_LastScene || sceneId != m_LastSceneInstanceId)
    {
        InvalidateCache();
        m_LastScene = ctx.scene;
        m_LastSceneInstanceId = sceneId;
    }

    if (ProjectManager::IsProjectLoaded())
    {
        const auto& s = ProjectManager::GetActiveProject()->GetSettings();
        uint32_t targetRes = s.shadowResolution;
        if (targetRes > 0 && targetRes != m_CurrentShadowResolution)
        {
            RecreateDirectionalShadowMap(targetRes, frame);
        }

        uint32_t targetPointRes = s.pointShadowResolution;
        if (targetPointRes > 0 && targetPointRes != m_CurrentPointShadowResolution)
        {
            RecreatePointShadowMap(targetPointRes, frame);
        }

        uint32_t targetSpotRes = s.spotShadowResolution;
        if (targetSpotRes > 0 && targetSpotRes != m_CurrentSpotShadowResolution)
        {
            RecreateSpotShadowMap(targetSpotRes, frame);
        }
    }

    RenderDirectionalShadowMap(ctx, frame);
    RenderPointShadowMap(ctx, frame);
    RenderSpotShadowMap(ctx, frame);
}

ShadowPass::~ShadowPass()
{
    glDeleteTextures(1, &m_NearStaticDepth);
    glDeleteTextures(1, &o_DirectionalShadowMap);
    glDeleteFramebuffers(1, &dirShadowFBO);
    glDeleteTextures(1, &o_PointShadowMap);
    glDeleteFramebuffers(1, &pointFBO);
    glDeleteTextures(1, &o_SpotShadowMap);
    glDeleteFramebuffers(1, &spotFBO);
}
