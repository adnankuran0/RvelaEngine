#include "rvelapch.h"
#include "ShadowPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderTypes.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TextureCache.h"
#include "Renderer/TerrainCache.h"
#include "Utils/ProjectManager.h"
#include "Core/Time.h"
#include "Asset/Types/ShaderAsset.h"
#include "Scene/Scene.h"

using namespace rv;

void ShadowPass::InvalidateCache()
{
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

    frame.registry.Register("DirectionalShadowMap", { RenderResourceType::Texture, o_DirectionalShadowMap });
    frame.registry.Register("PointShadowMap", { RenderResourceType::Texture, o_PointShadowMap });
    frame.registry.Register("SpotShadowMap", { RenderResourceType::Texture, o_SpotShadowMap });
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

    if (!ctx.directionalLight || !ctx.directionalLight->castShadows) return;

    bool isDirty = true;
    if (ctx.directionalLight->staticShadow)
    {
        if (m_CachedDirectionalShadow.valid &&
            !ctx.directionalLight->shadowDirty &&
            m_CachedDirectionalShadow.lightID == ctx.directionalLight->lightID &&
            m_CachedDirectionalShadow.direction == ctx.directionalLight->direction &&
            m_CachedDirectionalShadow.shadowBias == ctx.directionalLight->shadowBias &&
            m_CachedDirectionalShadow.normalBias == ctx.directionalLight->normalBias &&
            m_CachedDirectionalShadow.reverseCullFace == ctx.directionalLight->reverseCullFace)
        {
            bool cascadesMatch = true;
            for (int i = 0; i < NUM_SHADOW_CASCADES; ++i)
            {
                if (m_CachedDirectionalShadow.cascadeMatrices[i] != ctx.directionalLight->cascadeMatrices[i])
                {
                    cascadesMatch = false;
                    break;
                }
            }
            if (cascadesMatch)
                isDirty = false;
        }
    }

    if (!isDirty) return;

    glBindFramebuffer(GL_FRAMEBUFFER, dirShadowFBO);
    glViewport(0, 0, m_CurrentShadowResolution, m_CurrentShadowResolution);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_SCISSOR_TEST);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);
    glEnable(GL_DEPTH_CLAMP);

    bool reverseCull = ctx.directionalLight->reverseCullFace;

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

    auto BindShadowMaterial = [](Shader& shader, MaterialComponent* material, int& lastTransparencyMode) -> bool {
        auto transMode = material->GetTransparencyMode();
        bool isMasked = (transMode == TransparencyMode::AlphaScissor || transMode == TransparencyMode::DepthPrepass);
        int tModeInt = static_cast<int>(transMode);

        if (tModeInt != lastTransparencyMode)
        {
            shader.setInt("transparencyMode", tModeInt);
            lastTransparencyMode = tModeInt;
        }

        if (isMasked)
        {
            shader.setFloat("alphaCutoff", material->GetAlphaCutoff());
            shader.setVec4("albedoColor", material->GetAlbedoColor());
            shader.setVec2("UVScale", material->GetUVScale());
            shader.setVec2("UVOffset", material->GetUVOffset());

            bool useAlb = material->IsUsingAlbedoMap() && material->GetAlbedoTexture();
            shader.setBool("useAlbedoMap", useAlb);
            if (useAlb)
            {
                shader.setInt("albedoMap", 0);
                TextureCache::Get().GetOrCreate(material->GetAlbedoTexture()).Bind(0);
                material->GetSampler().Bind(0);
                return true;
            }
        }
        else
        {
            shader.setBool("useAlbedoMap", false);
        }

        return false;
    };

    auto BindCustomUniforms = [](Shader& shader, const MaterialInstance& inst, const ShaderAsset& shaderAsset) {
        const auto& overrides = inst.GetCustomUniformOverrides();
        const auto& cached = inst.GetCachedCustomUniforms();

        for (const auto& uDef : shaderAsset.uniforms)
        {
            if (uDef.engineTexture != EngineTextureType::None || uDef.type == ShaderUniformType::Texture2D)
                continue;

            CustomUniformValue val;
            auto itOver = overrides.find(uDef.name);
            if (itOver != overrides.end())
            {
                val = itOver->second;
            }
            else
            {
                auto itCached = cached.find(uDef.name);
                if (itCached != cached.end())
                    val = itCached->second;
                else
                {
                    val.type = uDef.type;
                    val.floatVal = uDef.floatVal;
                    val.intVal = uDef.intVal;
                    val.boolVal = uDef.boolVal;
                    val.vec2Val = uDef.vec2Val;
                    val.vec3Val = uDef.vec3Val;
                    val.vec4Val = uDef.vec4Val;
                }
            }

            switch (uDef.type)
            {
            case ShaderUniformType::Float:
                shader.setFloat(uDef.name, val.floatVal);
                break;
            case ShaderUniformType::Int:
                shader.setInt(uDef.name, val.intVal);
                break;
            case ShaderUniformType::Bool:
                shader.setBool(uDef.name, val.boolVal);
                break;
            case ShaderUniformType::Vec2:
                shader.setVec2(uDef.name, val.vec2Val);
                break;
            case ShaderUniformType::Vec3:
            case ShaderUniformType::Color3:
                shader.setVec3(uDef.name, val.vec3Val);
                break;
            case ShaderUniformType::Vec4:
            case ShaderUniformType::Color4:
                shader.setVec4(uDef.name, val.vec4Val);
                break;
            default:
                break;
            }
        }
    };

    Shader& shadowShader = ShaderManager::Get("DirectionalShadow");
    Shader& skeletalShadowShader = ShaderManager::Get("DirectionalShadow_Skeletal");
    float currentTime = static_cast<float>(Time::GetCurrentTime());

    GLint locLightSpace = shadowShader.GetUniformLocation("lightSpaceMatrix");
    GLint locModel = shadowShader.GetUniformLocation("model");
    GLint locVisFade = shadowShader.GetUniformLocation("u_VisibilityFade");
    GLint locTime = shadowShader.GetUniformLocation("u_Time");
    GLint locBillboard = shadowShader.GetUniformLocation("billboardMode");

    GLint locSkelLightSpace = skeletalShadowShader.GetUniformLocation("lightSpaceMatrix");
    GLint locSkelModel = skeletalShadowShader.GetUniformLocation("model");
    GLint locSkelVisFade = skeletalShadowShader.GetUniformLocation("u_VisibilityFade");
    GLint locSkelTime = skeletalShadowShader.GetUniformLocation("u_Time");

    for (int cascade = 0; cascade < NUM_SHADOW_CASCADES; ++cascade)
    {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_DirectionalShadowMap, 0, cascade);
        glClear(GL_DEPTH_BUFFER_BIT);

        const glm::mat4& cascadeMatrix = ctx.directionalLight->cascadeMatrices[cascade];
        Frustum cascadeFrustum;
        cascadeFrustum.Update(cascadeMatrix);

        if (!commands.empty())
        {
            Shader* lastBound = nullptr;
            CullMode lastCull = CullMode::Back;
            ApplyCull(lastCull);
            int lastBillboard = 0;
            int lastTransparencyMode = -1;
            float lastVisFade = -1.0f;
            const MeshRendererComponent* lastBoundMesh = nullptr;

            for (auto& command : commands) {
                if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
                if (!command.mesh->IsCastShadow()) continue;
                if (command.mesh->worldAABB.IsValid() && !cascadeFrustum.Intersects(command.mesh->worldAABB)) continue;

                auto& material = command.material;
                if (material->GetTransparencyMode() == TransparencyMode::Alpha) continue;

                bool hasCustom = material->HasCustomShader();
                Ref<ShaderAsset> customAsset = hasCustom ? material->GetCustomShaderAsset() : nullptr;
                if (hasCustom && (!customAsset || !customAsset->compileSuccess || !customAsset->directionalShadowShader))
                    hasCustom = false;

                Shader* currentShader = hasCustom ? customAsset->directionalShadowShader.get() : &shadowShader;
                if (currentShader != lastBound)
                {
                    currentShader->use();
                    if (!hasCustom)
                    {
                        if (locLightSpace != -1) glUniformMatrix4fv(locLightSpace, 1, GL_FALSE, glm::value_ptr(cascadeMatrix));
                        if (locTime != -1) glUniform1f(locTime, currentTime);
                        if (locBillboard != -1) glUniform1i(locBillboard, 0);
                    }
                    else
                    {
                        currentShader->setMat4("lightSpaceMatrix", cascadeMatrix);
                        currentShader->setFloat("u_Time", currentTime);
                    }
                    lastBound = currentShader;
                    lastBillboard = 0;
                    lastTransparencyMode = -1;
                    lastVisFade = -1.0f;
                }

                if (hasCustom)
                {
                    BindCustomUniforms(*currentShader, material->GetInstance(), *customAsset);
                }

                CullMode effectiveCull = (hasCustom && customAsset->renderModes.hasCullMode)
                    ? customAsset->renderModes.cullMode
                    : material->GetCullMode();
                if (effectiveCull != lastCull)
                {
                    ApplyCull(effectiveCull);
                    lastCull = effectiveCull;
                }

                int bbMode = static_cast<int>(material->GetBillboardMode());
                if (bbMode != lastBillboard)
                {
                    if (!hasCustom && locBillboard != -1)
                        glUniform1i(locBillboard, bbMode);
                    else
                        currentShader->setInt("billboardMode", bbMode);
                    lastBillboard = bbMode;
                }

                bool boundTexture = BindShadowMaterial(*currentShader, material, lastTransparencyMode);

                if (!hasCustom)
                {
                    if (locModel != -1)
                        glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(command.transform->GetWorldMatrix()));
                    if (command.visibilityFade != lastVisFade)
                    {
                        if (locVisFade != -1) glUniform1f(locVisFade, command.visibilityFade);
                        lastVisFade = command.visibilityFade;
                    }
                }
                else
                {
                    currentShader->setMat4("model", command.transform->GetWorldMatrix());
                    currentShader->setFloat("u_VisibilityFade", command.visibilityFade);
                }

                if (command.mesh != lastBoundMesh)
                {
                    command.mesh->Bind();
                    lastBoundMesh = command.mesh;
                }

                glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT, (const void*)(uintptr_t)(command.indexOffset * sizeof(unsigned int)));

                if (boundTexture)
                {
                    glBindSampler(0, 0);
                }
            }
        }

        if (!ctx.directionalLight->staticShadow && !skeletalCommands.empty())
        {
            Shader* lastBound = nullptr;
            CullMode lastCull = CullMode::Back;
            ApplyCull(lastCull);
            int lastTransparencyMode = -1;
            float lastVisFade = -1.0f;
            const SkeletalMeshRendererComponent* lastBoundSkel = nullptr;

            for (auto& command : skeletalCommands) {
                if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
                if (!command.mesh->IsCastShadow()) continue;
                if (command.mesh->worldAABB.IsValid() && !cascadeFrustum.Intersects(command.mesh->worldAABB)) continue;

                auto& material = command.material;
                if (material->GetTransparencyMode() == TransparencyMode::Alpha) continue;

                bool hasCustom = material->HasCustomShader();
                Ref<ShaderAsset> customAsset = hasCustom ? material->GetCustomShaderAsset() : nullptr;
                if (hasCustom && (!customAsset || !customAsset->compileSuccess || !customAsset->skeletalDirectionalShadowShader))
                    hasCustom = false;

                Shader* currentShader = hasCustom ? customAsset->skeletalDirectionalShadowShader.get() : &skeletalShadowShader;
                if (currentShader != lastBound)
                {
                    currentShader->use();
                    if (!hasCustom)
                    {
                        if (locSkelLightSpace != -1) glUniformMatrix4fv(locSkelLightSpace, 1, GL_FALSE, glm::value_ptr(cascadeMatrix));
                        if (locSkelTime != -1) glUniform1f(locSkelTime, currentTime);
                    }
                    else
                    {
                        currentShader->setMat4("lightSpaceMatrix", cascadeMatrix);
                        currentShader->setFloat("u_Time", currentTime);
                    }
                    lastBound = currentShader;
                    lastTransparencyMode = -1;
                    lastVisFade = -1.0f;
                }

                if (hasCustom)
                {
                    BindCustomUniforms(*currentShader, material->GetInstance(), *customAsset);
                }

                CullMode effectiveCull = (hasCustom && customAsset->renderModes.hasCullMode)
                    ? customAsset->renderModes.cullMode
                    : material->GetCullMode();
                if (effectiveCull != lastCull)
                {
                    ApplyCull(effectiveCull);
                    lastCull = effectiveCull;
                }

                bool boundTexture = BindShadowMaterial(*currentShader, material, lastTransparencyMode);

                if (!hasCustom)
                {
                    if (locSkelModel != -1)
                        glUniformMatrix4fv(locSkelModel, 1, GL_FALSE, glm::value_ptr(command.transform->GetWorldMatrix()));
                    if (command.visibilityFade != lastVisFade)
                    {
                        if (locSkelVisFade != -1) glUniform1f(locSkelVisFade, command.visibilityFade);
                        lastVisFade = command.visibilityFade;
                    }
                }
                else
                {
                    currentShader->setMat4("model", command.transform->GetWorldMatrix());
                    currentShader->setFloat("u_VisibilityFade", command.visibilityFade);
                }

                GLint boneLoc = glGetUniformLocation(currentShader->ID, "u_BoneMatrices");
                if (boneLoc != -1 && command.skeleton && !command.skeleton->skinningPalette.empty())
                {
                    GLsizei uploadCount = static_cast<GLsizei>(std::min(command.skeleton->skinningPalette.size(), MAX_BONES));
                    glUniformMatrix4fv(
                        boneLoc,
                        uploadCount,
                        GL_FALSE,
                        glm::value_ptr(command.skeleton->skinningPalette[0])
                    );
                }

                if (command.mesh != lastBoundSkel)
                {
                    command.mesh->Bind();
                    lastBoundSkel = command.mesh;
                }

                glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);

                if (boundTexture)
                {
                    glBindSampler(0, 0);
                }
            }
        }

        if (!frame.terrainCommands.empty())
        {
            Shader& terrainShadowShader = ShaderManager::Get("TerrainDirectionalShadow");
            terrainShadowShader.use();
            terrainShadowShader.setMat4("lightSpaceMatrix", cascadeMatrix);
            glDisable(GL_CULL_FACE);

            glm::vec3 morphOrigin = ctx.camera ? ctx.camera->Position : glm::vec3(0.0f);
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
                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;

                TerrainCache::Get().RenderTreesDirectionalOrSpotShadow(
                    *gpu,
                    *command.asset,
                    *command.transform,
                    *command.terrain,
                    morphOrigin,
                    cascadeFrustum,
                    cascadeMatrix,
                    reverseCull
                );
                if (cascade <= 1)
                {
                    TerrainCache::Get().RenderGrassDirectionalShadow(*gpu, *command.asset, *command.terrain, cascadeMatrix);
                }
            }
        }
    }

    m_CachedDirectionalShadow.valid = true;
    m_CachedDirectionalShadow.lightID = ctx.directionalLight->lightID;
    m_CachedDirectionalShadow.direction = ctx.directionalLight->direction;
    m_CachedDirectionalShadow.shadowBias = ctx.directionalLight->shadowBias;
    m_CachedDirectionalShadow.normalBias = ctx.directionalLight->normalBias;
    m_CachedDirectionalShadow.reverseCullFace = ctx.directionalLight->reverseCullFace;
    for (int i = 0; i < NUM_SHADOW_CASCADES; ++i)
    {
        m_CachedDirectionalShadow.cascadeMatrices[i] = ctx.directionalLight->cascadeMatrices[i];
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

    glBindFramebuffer(GL_FRAMEBUFFER, pointFBO);
    glViewport(0, 0, m_CurrentPointShadowResolution, m_CurrentPointShadowResolution);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_SCISSOR_TEST);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);

    auto BindCustomUniforms = [](Shader& shader, const MaterialInstance& inst, const ShaderAsset& shaderAsset) {
        const auto& overrides = inst.GetCustomUniformOverrides();
        const auto& cached = inst.GetCachedCustomUniforms();

        for (const auto& uDef : shaderAsset.uniforms)
        {
            if (uDef.engineTexture != EngineTextureType::None || uDef.type == ShaderUniformType::Texture2D)
                continue;

            CustomUniformValue val;
            auto itOver = overrides.find(uDef.name);
            if (itOver != overrides.end())
            {
                val = itOver->second;
            }
            else
            {
                auto itCached = cached.find(uDef.name);
                if (itCached != cached.end())
                    val = itCached->second;
                else
                {
                    val.type = uDef.type;
                    val.floatVal = uDef.floatVal;
                    val.intVal = uDef.intVal;
                    val.boolVal = uDef.boolVal;
                    val.vec2Val = uDef.vec2Val;
                    val.vec3Val = uDef.vec3Val;
                    val.vec4Val = uDef.vec4Val;
                }
            }

            switch (uDef.type)
            {
            case ShaderUniformType::Float:
                shader.setFloat(uDef.name, val.floatVal);
                break;
            case ShaderUniformType::Int:
                shader.setInt(uDef.name, val.intVal);
                break;
            case ShaderUniformType::Bool:
                shader.setBool(uDef.name, val.boolVal);
                break;
            case ShaderUniformType::Vec2:
                shader.setVec2(uDef.name, val.vec2Val);
                break;
            case ShaderUniformType::Vec3:
            case ShaderUniformType::Color3:
                shader.setVec3(uDef.name, val.vec3Val);
                break;
            case ShaderUniformType::Vec4:
            case ShaderUniformType::Color4:
                shader.setVec4(uDef.name, val.vec4Val);
                break;
            default:
                break;
            }
        }
    };

    auto BindShadowMaterial = [](Shader& shader, MaterialComponent* material, int& lastTransparencyMode, bool& lastUseAlbedo) -> bool {
        auto transMode = material->GetTransparencyMode();
        bool isMasked = (transMode == TransparencyMode::AlphaScissor || transMode == TransparencyMode::DepthPrepass);
        int tModeInt = static_cast<int>(transMode);

        if (tModeInt != lastTransparencyMode)
        {
            shader.setInt("transparencyMode", tModeInt);
            lastTransparencyMode = tModeInt;
        }

        if (isMasked)
        {
            shader.setFloat("alphaCutoff", material->GetAlphaCutoff());
            shader.setVec4("albedoColor", material->GetAlbedoColor());
            shader.setVec2("UVScale", material->GetUVScale());
            shader.setVec2("UVOffset", material->GetUVOffset());

            bool useAlb = material->IsUsingAlbedoMap() && material->GetAlbedoTexture();
            if (useAlb != lastUseAlbedo)
            {
                shader.setBool("useAlbedoMap", useAlb);
                lastUseAlbedo = useAlb;
            }
            if (useAlb)
            {
                shader.setInt("albedoMap", 0);
                TextureCache::Get().GetOrCreate(material->GetAlbedoTexture()).Bind(0);
                material->GetSampler().Bind(0);
                return true;
            }
        }
        else if (lastUseAlbedo)
        {
            shader.setBool("useAlbedoMap", false);
            lastUseAlbedo = false;
        }

        return false;
    };

    Shader& pointShadowShader = ShaderManager::Get("PointShadow");
    Shader& skeletalPointShadowShader = ShaderManager::Get("PointShadow_Skeletal");
    float currentTime = static_cast<float>(Time::GetCurrentTime());

    GLint locPtShadowMatrix = pointShadowShader.GetUniformLocation("shadowMatrix");
    GLint locPtLightPos = pointShadowShader.GetUniformLocation("lightPos");
    GLint locPtFarPlane = pointShadowShader.GetUniformLocation("far_plane");
    GLint locPtBaseLayer = pointShadowShader.GetUniformLocation("baseLayer");
    GLint locPtCurrentFace = pointShadowShader.GetUniformLocation("currentFace");
    GLint locPtModel = pointShadowShader.GetUniformLocation("model");
    GLint locPtVisFade = pointShadowShader.GetUniformLocation("u_VisibilityFade");
    GLint locPtTime = pointShadowShader.GetUniformLocation("u_Time");
    GLint locPtBillboard = pointShadowShader.GetUniformLocation("billboardMode");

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

        for (unsigned int face = 0; face < 6; ++face)
        {
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, o_PointShadowMap, 0, baseLayer + face);
            glClear(GL_DEPTH_BUFFER_BIT);

            Frustum faceFrustum;
            faceFrustum.Update(shadowTransforms[face]);

            if (!commands.empty())
            {
                Shader* lastBound = nullptr;
                CullMode lastCull = CullMode::Back;
                int lastBillboard = 0;
                int lastTransparencyMode = -1;
                bool lastUseAlbedo = false;
                float lastVisFade = -1.0f;
                const MeshRendererComponent* lastBoundMesh = nullptr;

                for (auto& command : commands)
                {
                    if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
                    if (!command.mesh->IsCastShadow()) continue;
                    if (command.mesh->worldAABB.IsValid())
                    {
                        glm::vec3 closest = glm::clamp(lightPos, command.mesh->worldAABB.min, command.mesh->worldAABB.max);
                        glm::vec3 d = lightPos - closest;
                        if (glm::dot(d, d) > lightRadiusSq) continue;
                        if (!faceFrustum.Intersects(command.mesh->worldAABB)) continue;
                    }

                    auto& material = command.material;
                    if (material->GetTransparencyMode() == TransparencyMode::Alpha) continue;

                    bool hasCustom = material->HasCustomShader();
                    Ref<ShaderAsset> customAsset = hasCustom ? material->GetCustomShaderAsset() : nullptr;
                    if (hasCustom && (!customAsset || !customAsset->compileSuccess || !customAsset->pointShadowShader))
                        hasCustom = false;

                    Shader* currentShader = hasCustom ? customAsset->pointShadowShader.get() : &pointShadowShader;
                    if (currentShader != lastBound)
                    {
                        currentShader->use();
                        if (!hasCustom)
                        {
                            if (locPtFarPlane != -1) glUniform1f(locPtFarPlane, far_plane);
                            if (locPtLightPos != -1) glUniform3fv(locPtLightPos, 1, glm::value_ptr(lightPos));
                            if (locPtBaseLayer != -1) glUniform1i(locPtBaseLayer, baseLayer);
                            if (locPtCurrentFace != -1) glUniform1i(locPtCurrentFace, face);
                            if (locPtShadowMatrix != -1) glUniformMatrix4fv(locPtShadowMatrix, 1, GL_FALSE, glm::value_ptr(shadowTransforms[face]));
                            if (locPtTime != -1) glUniform1f(locPtTime, currentTime);
                            if (locPtBillboard != -1) glUniform1i(locPtBillboard, 0);
                        }
                        else
                        {
                            currentShader->setFloat("far_plane", far_plane);
                            currentShader->setVec3("lightPos", lightPos);
                            currentShader->setInt("baseLayer", baseLayer);
                            currentShader->setInt("currentFace", face);
                            currentShader->setMat4("shadowMatrix", shadowTransforms[face]);
                            currentShader->setFloat("u_Time", currentTime);
                        }
                        lastBound = currentShader;
                        lastBillboard = 0;
                        lastTransparencyMode = -1;
                        lastUseAlbedo = false;
                        lastVisFade = -1.0f;
                    }

                    if (hasCustom)
                    {
                        BindCustomUniforms(*currentShader, material->GetInstance(), *customAsset);
                    }

                    CullMode effectiveCull = (hasCustom && customAsset->renderModes.hasCullMode)
                        ? customAsset->renderModes.cullMode
                        : material->GetCullMode();

                    if (effectiveCull != lastCull)
                    {
                        if (effectiveCull == CullMode::Disabled) {
                            glDisable(GL_CULL_FACE);
                        }
                        else {
                            glEnable(GL_CULL_FACE);
                            if (light.reverseCullFace)
                                glCullFace(effectiveCull == CullMode::Back ? GL_FRONT : GL_BACK);
                            else
                                glCullFace(effectiveCull == CullMode::Back ? GL_BACK : GL_FRONT);
                        }
                        lastCull = effectiveCull;
                    }

                    int bbMode = static_cast<int>(material->GetBillboardMode());
                    if (bbMode != lastBillboard)
                    {
                        if (!hasCustom && locPtBillboard != -1)
                            glUniform1i(locPtBillboard, bbMode);
                        else
                            currentShader->setInt("billboardMode", bbMode);
                        lastBillboard = bbMode;
                    }

                    bool boundTexture = BindShadowMaterial(*currentShader, material, lastTransparencyMode, lastUseAlbedo);

                    if (!hasCustom)
                    {
                        if (locPtModel != -1)
                            glUniformMatrix4fv(locPtModel, 1, GL_FALSE, glm::value_ptr(command.transform->GetWorldMatrix()));
                        if (command.visibilityFade != lastVisFade)
                        {
                            if (locPtVisFade != -1) glUniform1f(locPtVisFade, command.visibilityFade);
                            lastVisFade = command.visibilityFade;
                        }
                    }
                    else
                    {
                        currentShader->setMat4("model", command.transform->GetWorldMatrix());
                        currentShader->setFloat("u_VisibilityFade", command.visibilityFade);
                    }

                    if (command.mesh != lastBoundMesh)
                    {
                        command.mesh->Bind();
                        lastBoundMesh = command.mesh;
                    }

                    glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT, (const void*)(uintptr_t)(command.indexOffset * sizeof(unsigned int)));

                    if (boundTexture)
                    {
                        glBindSampler(0, 0);
                    }
                }
            }

            if (!light.staticShadow && !skeletalCommands.empty())
            {
                Shader* lastBound = nullptr;
                CullMode lastCull = CullMode::Back;
                int lastTransparencyMode = -1;
                bool lastUseAlbedo = false;
                const SkeletalMeshRendererComponent* lastBoundSkel = nullptr;

                for (auto& command : skeletalCommands)
                {
                    if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
                    if (!command.mesh->IsCastShadow()) continue;
                    if (command.mesh->worldAABB.IsValid())
                    {
                        glm::vec3 closest = glm::clamp(lightPos, command.mesh->worldAABB.min, command.mesh->worldAABB.max);
                        glm::vec3 d = lightPos - closest;
                        if (glm::dot(d, d) > lightRadiusSq) continue;
                        if (!faceFrustum.Intersects(command.mesh->worldAABB)) continue;
                    }

                    auto& material = command.material;
                    if (material->GetTransparencyMode() == TransparencyMode::Alpha) continue;

                    bool hasCustom = material->HasCustomShader();
                    Ref<ShaderAsset> customAsset = hasCustom ? material->GetCustomShaderAsset() : nullptr;
                    if (hasCustom && (!customAsset || !customAsset->compileSuccess || !customAsset->skeletalPointShadowShader))
                        hasCustom = false;

                    Shader* currentShader = hasCustom ? customAsset->skeletalPointShadowShader.get() : &skeletalPointShadowShader;
                    if (currentShader != lastBound)
                    {
                        currentShader->use();
                        currentShader->setFloat("far_plane", far_plane);
                        currentShader->setVec3("lightPos", lightPos);
                        currentShader->setInt("baseLayer", baseLayer);
                        currentShader->setInt("currentFace", face);
                        currentShader->setMat4("shadowMatrix", shadowTransforms[face]);
                        currentShader->setFloat("u_Time", currentTime);
                        lastBound = currentShader;
                        lastTransparencyMode = -1;
                        lastUseAlbedo = false;
                    }

                    if (hasCustom)
                    {
                        BindCustomUniforms(*currentShader, material->GetInstance(), *customAsset);
                    }

                    CullMode effectiveCull = (hasCustom && customAsset->renderModes.hasCullMode)
                        ? customAsset->renderModes.cullMode
                        : material->GetCullMode();

                    if (effectiveCull != lastCull)
                    {
                        if (effectiveCull == CullMode::Disabled) {
                            glDisable(GL_CULL_FACE);
                        }
                        else {
                            glEnable(GL_CULL_FACE);
                            if (light.reverseCullFace)
                                glCullFace(effectiveCull == CullMode::Back ? GL_FRONT : GL_BACK);
                            else
                                glCullFace(effectiveCull == CullMode::Back ? GL_BACK : GL_FRONT);
                        }
                        lastCull = effectiveCull;
                    }

                    bool boundTexture = BindShadowMaterial(*currentShader, material, lastTransparencyMode, lastUseAlbedo);

                    currentShader->setMat4("model", command.transform->GetWorldMatrix());
                    currentShader->setFloat("u_VisibilityFade", command.visibilityFade);

                    GLint boneLoc = glGetUniformLocation(currentShader->ID, "u_BoneMatrices");
                    if (boneLoc != -1 && command.skeleton && !command.skeleton->skinningPalette.empty())
                    {
                        GLsizei uploadCount = static_cast<GLsizei>(std::min(command.skeleton->skinningPalette.size(), MAX_BONES));
                        glUniformMatrix4fv(
                            boneLoc,
                            uploadCount,
                            GL_FALSE,
                            glm::value_ptr(command.skeleton->skinningPalette[0])
                        );
                    }

                    if (command.mesh != lastBoundSkel)
                    {
                        command.mesh->Bind();
                        lastBoundSkel = command.mesh;
                    }

                    glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);

                    if (boundTexture)
                    {
                        glBindSampler(0, 0);
                    }
                }
            }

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

    glBindFramebuffer(GL_FRAMEBUFFER, spotFBO);
    glViewport(0, 0, m_CurrentSpotShadowResolution, m_CurrentSpotShadowResolution);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_SCISSOR_TEST);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);

    auto BindShadowMaterial = [](Shader& shader, MaterialComponent* material, int& lastTransparencyMode, bool& lastUseAlbedo) -> bool {
        auto transMode = material->GetTransparencyMode();
        bool isMasked = (transMode == TransparencyMode::AlphaScissor || transMode == TransparencyMode::DepthPrepass);
        int tModeInt = static_cast<int>(transMode);

        if (tModeInt != lastTransparencyMode)
        {
            shader.setInt("transparencyMode", tModeInt);
            lastTransparencyMode = tModeInt;
        }

        if (isMasked)
        {
            shader.setFloat("alphaCutoff", material->GetAlphaCutoff());
            shader.setVec4("albedoColor", material->GetAlbedoColor());
            shader.setVec2("UVScale", material->GetUVScale());
            shader.setVec2("UVOffset", material->GetUVOffset());

            bool useAlb = material->IsUsingAlbedoMap() && material->GetAlbedoTexture();
            if (useAlb != lastUseAlbedo)
            {
                shader.setBool("useAlbedoMap", useAlb);
                lastUseAlbedo = useAlb;
            }
            if (useAlb)
            {
                shader.setInt("albedoMap", 0);
                TextureCache::Get().GetOrCreate(material->GetAlbedoTexture()).Bind(0);
                material->GetSampler().Bind(0);
                return true;
            }
        }
        else if (lastUseAlbedo)
        {
            shader.setBool("useAlbedoMap", false);
            lastUseAlbedo = false;
        }

        return false;
    };

    auto BindCustomUniforms = [](Shader& shader, const MaterialInstance& inst, const ShaderAsset& shaderAsset) {
        const auto& overrides = inst.GetCustomUniformOverrides();
        const auto& cached = inst.GetCachedCustomUniforms();

        for (const auto& uDef : shaderAsset.uniforms)
        {
            if (uDef.engineTexture != EngineTextureType::None || uDef.type == ShaderUniformType::Texture2D)
                continue;

            CustomUniformValue val;
            auto itOver = overrides.find(uDef.name);
            if (itOver != overrides.end())
            {
                val = itOver->second;
            }
            else
            {
                auto itCached = cached.find(uDef.name);
                if (itCached != cached.end())
                    val = itCached->second;
                else
                {
                    val.type = uDef.type;
                    val.floatVal = uDef.floatVal;
                    val.intVal = uDef.intVal;
                    val.boolVal = uDef.boolVal;
                    val.vec2Val = uDef.vec2Val;
                    val.vec3Val = uDef.vec3Val;
                    val.vec4Val = uDef.vec4Val;
                }
            }

            switch (uDef.type)
            {
            case ShaderUniformType::Float:
                shader.setFloat(uDef.name, val.floatVal);
                break;
            case ShaderUniformType::Int:
                shader.setInt(uDef.name, val.intVal);
                break;
            case ShaderUniformType::Bool:
                shader.setBool(uDef.name, val.boolVal);
                break;
            case ShaderUniformType::Vec2:
                shader.setVec2(uDef.name, val.vec2Val);
                break;
            case ShaderUniformType::Vec3:
            case ShaderUniformType::Color3:
                shader.setVec3(uDef.name, val.vec3Val);
                break;
            case ShaderUniformType::Vec4:
            case ShaderUniformType::Color4:
                shader.setVec4(uDef.name, val.vec4Val);
                break;
            default:
                break;
            }
        }
    };

    Shader& shadowShader = ShaderManager::Get("DirectionalShadow");
    Shader& skeletalShadowShader = ShaderManager::Get("DirectionalShadow_Skeletal");
    float currentTime = static_cast<float>(Time::GetCurrentTime());

    GLint locSpotLightSpace = shadowShader.GetUniformLocation("lightSpaceMatrix");
    GLint locSpotModel = shadowShader.GetUniformLocation("model");
    GLint locSpotVisFade = shadowShader.GetUniformLocation("u_VisibilityFade");
    GLint locSpotTime = shadowShader.GetUniformLocation("u_Time");
    GLint locSpotBillboard = shadowShader.GetUniformLocation("billboardMode");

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

        bool reverseCull = light.reverseCullFace;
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

        Frustum spotFrustum;
        spotFrustum.Update(lightSpace);

        if (!commands.empty())
        {
            Shader* lastBound = nullptr;
            CullMode lastCull = CullMode::Back;
            ApplyCull(lastCull);
            int lastBillboard = 0;
            int lastTransparencyMode = -1;
            bool lastUseAlbedo = false;
            float lastVisFade = -1.0f;
            const MeshRendererComponent* lastBoundMesh = nullptr;

            for (auto& command : commands) {
                if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
                if (!command.mesh->IsCastShadow()) continue;
                if (command.mesh->worldAABB.IsValid())
                {
                    glm::vec3 closest = glm::clamp(light.position, command.mesh->worldAABB.min, command.mesh->worldAABB.max);
                    glm::vec3 d = light.position - closest;
                    if (glm::dot(d, d) > light.radius * light.radius) continue;
                    if (!spotFrustum.Intersects(command.mesh->worldAABB)) continue;
                }

                auto& material = command.material;
                if (material->GetTransparencyMode() == TransparencyMode::Alpha) continue;

                bool hasCustom = material->HasCustomShader();
                Ref<ShaderAsset> customAsset = hasCustom ? material->GetCustomShaderAsset() : nullptr;
                if (hasCustom && (!customAsset || !customAsset->compileSuccess || !customAsset->directionalShadowShader))
                    hasCustom = false;

                Shader* currentShader = hasCustom ? customAsset->directionalShadowShader.get() : &shadowShader;
                if (currentShader != lastBound)
                {
                    currentShader->use();
                    if (!hasCustom)
                    {
                        if (locSpotLightSpace != -1) glUniformMatrix4fv(locSpotLightSpace, 1, GL_FALSE, glm::value_ptr(lightSpace));
                        if (locSpotTime != -1) glUniform1f(locSpotTime, currentTime);
                        if (locSpotBillboard != -1) glUniform1i(locSpotBillboard, 0);
                    }
                    else
                    {
                        currentShader->setMat4("lightSpaceMatrix", lightSpace);
                        currentShader->setFloat("u_Time", currentTime);
                    }
                    lastBound = currentShader;
                    lastBillboard = 0;
                    lastTransparencyMode = -1;
                    lastUseAlbedo = false;
                    lastVisFade = -1.0f;
                }

                if (hasCustom)
                {
                    BindCustomUniforms(*currentShader, material->GetInstance(), *customAsset);
                }

                CullMode effectiveCull = (hasCustom && customAsset->renderModes.hasCullMode)
                    ? customAsset->renderModes.cullMode
                    : material->GetCullMode();
                if (effectiveCull != lastCull)
                {
                    ApplyCull(effectiveCull);
                    lastCull = effectiveCull;
                }

                int bbMode = static_cast<int>(material->GetBillboardMode());
                if (bbMode != lastBillboard)
                {
                    if (!hasCustom && locSpotBillboard != -1)
                        glUniform1i(locSpotBillboard, bbMode);
                    else
                        currentShader->setInt("billboardMode", bbMode);
                    lastBillboard = bbMode;
                }

                bool boundTexture = BindShadowMaterial(*currentShader, material, lastTransparencyMode, lastUseAlbedo);

                if (!hasCustom)
                {
                    if (locSpotModel != -1)
                        glUniformMatrix4fv(locSpotModel, 1, GL_FALSE, glm::value_ptr(command.transform->GetWorldMatrix()));
                    if (command.visibilityFade != lastVisFade)
                    {
                        if (locSpotVisFade != -1) glUniform1f(locSpotVisFade, command.visibilityFade);
                        lastVisFade = command.visibilityFade;
                    }
                }
                else
                {
                    currentShader->setMat4("model", command.transform->GetWorldMatrix());
                    currentShader->setFloat("u_VisibilityFade", command.visibilityFade);
                }

                if (command.mesh != lastBoundMesh)
                {
                    command.mesh->Bind();
                    lastBoundMesh = command.mesh;
                }

                glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT, (const void*)(uintptr_t)(command.indexOffset * sizeof(unsigned int)));

                if (boundTexture)
                {
                    glBindSampler(0, 0);
                }
            }
        }

        if (!light.staticShadow && !skeletalCommands.empty())
        {
            Shader* lastBound = nullptr;
            CullMode lastCull = CullMode::Back;
            ApplyCull(lastCull);
            int lastTransparencyMode = -1;
            bool lastUseAlbedo = false;
            const SkeletalMeshRendererComponent* lastBoundSkel = nullptr;

            for (auto& command : skeletalCommands) {
                if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
                if (!command.mesh->IsCastShadow()) continue;
                if (command.mesh->worldAABB.IsValid())
                {
                    glm::vec3 closest = glm::clamp(light.position, command.mesh->worldAABB.min, command.mesh->worldAABB.max);
                    glm::vec3 d = light.position - closest;
                    if (glm::dot(d, d) > light.radius * light.radius) continue;
                    if (!spotFrustum.Intersects(command.mesh->worldAABB)) continue;
                }

                auto& material = command.material;
                if (material->GetTransparencyMode() == TransparencyMode::Alpha) continue;

                bool hasCustom = material->HasCustomShader();
                Ref<ShaderAsset> customAsset = hasCustom ? material->GetCustomShaderAsset() : nullptr;
                if (hasCustom && (!customAsset || !customAsset->compileSuccess || !customAsset->skeletalDirectionalShadowShader))
                    hasCustom = false;

                Shader* currentShader = hasCustom ? customAsset->skeletalDirectionalShadowShader.get() : &skeletalShadowShader;
                if (currentShader != lastBound)
                {
                    currentShader->use();
                    currentShader->setMat4("lightSpaceMatrix", lightSpace);
                    currentShader->setFloat("u_Time", currentTime);
                    lastBound = currentShader;
                    lastTransparencyMode = -1;
                    lastUseAlbedo = false;
                }

                if (hasCustom)
                {
                    BindCustomUniforms(*currentShader, material->GetInstance(), *customAsset);
                }

                CullMode effectiveCull = (hasCustom && customAsset->renderModes.hasCullMode)
                    ? customAsset->renderModes.cullMode
                    : material->GetCullMode();
                if (effectiveCull != lastCull)
                {
                    ApplyCull(effectiveCull);
                    lastCull = effectiveCull;
                }

                bool boundTexture = BindShadowMaterial(*currentShader, material, lastTransparencyMode, lastUseAlbedo);

                currentShader->setMat4("model", command.transform->GetWorldMatrix());
                currentShader->setFloat("u_VisibilityFade", command.visibilityFade);

                GLint boneLoc = glGetUniformLocation(currentShader->ID, "u_BoneMatrices");
                if (boneLoc != -1 && command.skeleton && !command.skeleton->skinningPalette.empty())
                {
                    GLsizei uploadCount = static_cast<GLsizei>(std::min(command.skeleton->skinningPalette.size(), MAX_BONES));
                    glUniformMatrix4fv(
                        boneLoc,
                        uploadCount,
                        GL_FALSE,
                        glm::value_ptr(command.skeleton->skinningPalette[0])
                    );
                }

                if (command.mesh != lastBoundSkel)
                {
                    command.mesh->Bind();
                    lastBoundSkel = command.mesh;
                }

                glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);

                if (boundTexture)
                {
                    glBindSampler(0, 0);
                }
            }
        }

        if (!frame.terrainCommands.empty())
        {
            Shader& terrainSpotShader = ShaderManager::Get("TerrainDirectionalShadow");
            terrainSpotShader.use();
            terrainSpotShader.setMat4("lightSpaceMatrix", lightSpace);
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
                    if (glm::dot(d, d) > light.radius * light.radius) continue;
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
    m_CurrentShadowResolution = resolution;
    m_CachedDirectionalShadow = {};

    if (o_DirectionalShadowMap != 0)
        glDeleteTextures(1, &o_DirectionalShadowMap);
    if (dirShadowFBO != 0)
        glDeleteFramebuffers(1, &dirShadowFBO);

    InitDirectionalShadowMap();
    frame.registry.Register("DirectionalShadowMap", { RenderResourceType::Texture, o_DirectionalShadowMap });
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
    frame.registry.Register("PointShadowMap", { RenderResourceType::Texture, o_PointShadowMap });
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
    frame.registry.Register("SpotShadowMap", { RenderResourceType::Texture, o_SpotShadowMap });
}

void ShadowPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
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
    glDeleteTextures(1, &o_DirectionalShadowMap);
    glDeleteFramebuffers(1, &dirShadowFBO);
    glDeleteTextures(1, &o_PointShadowMap);
    glDeleteFramebuffers(1, &pointFBO);
    glDeleteTextures(1, &o_SpotShadowMap);
    glDeleteFramebuffers(1, &spotFBO);
}
