#include "rvelapch.h"
#include "Core/Profiler.h"
#include "LightingPass.h"
#include "Renderer/Impostors.h"
#include "Core/Log.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TerrainCache.h"
#include "Renderer/ReflectionProbeManager.h"
#include "Renderer/MaterialBinder.h"
#include "Scene/Scene.h"
#include "Scene/Environment.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Core/ProjectManager.h"
#include "Core/Time.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <array>
#include <type_traits>
#include <vector>

using namespace rv;

namespace {

glm::vec4 TerrainToonShade(const TerrainComponent& terrain)
{
    return glm::vec4(terrain.toonShadeColor, terrain.toonThreshold);
}

glm::vec4 TerrainToonControls(const TerrainComponent& terrain)
{
    return glm::vec4(terrain.toonSmoothness, static_cast<float>(terrain.toonLightSteps),
                     terrain.toonAmbientStrength, terrain.toonSpecularStrength);
}

constexpr size_t MaxDeferredToonTerrains = 32;

struct DeferredTerrainStyles
{
    std::array<const TerrainRenderCommand*, MaxDeferredToonTerrains> entries;
    size_t count = 0;

    bool Collect(const std::vector<TerrainRenderCommand>& commands, GLuint entityTexture)
    {
        for (const auto& command : commands)
        {
            if (!command.terrain || command.terrain->shadingMode != ShadingMode::Toon)
                continue;
            if (count == entries.size())
                return false;
            entries[count++] = &command;
        }
        return count == 0 || commands.size() == 1 || entityTexture != 0;
    }

    void Bind(Shader& shader, bool singleTerrain)
    {
        std::sort(entries.begin(), entries.begin() + count, [](const auto* a, const auto* b) {
            return a->entityId < b->entityId;
        });
        std::array<GLuint, MaxDeferredToonTerrains> entities;
        std::array<glm::vec4, MaxDeferredToonTerrains> shades, controls;
        for (size_t i = 0; i < count; ++i)
        {
            entities[i] = entries[i]->entityId;
            shades[i] = TerrainToonShade(*entries[i]->terrain);
            controls[i] = TerrainToonControls(*entries[i]->terrain);
        }
        const auto size = static_cast<GLsizei>(count);
        shader.setInt("u_ToonCount", singleTerrain ? 0 : size);
        if (!singleTerrain)
            glUniform1uiv(shader.GetUniformLocation("u_ToonEntities[0]"), size, entities.data());
        glUniform4fv(shader.GetUniformLocation("u_ToonShade[0]"), size, glm::value_ptr(shades[0]));
        glUniform4fv(shader.GetUniformLocation("u_ToonControls[0]"), size, glm::value_ptr(controls[0]));
    }
};

}

void LightingPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc screenDesc;
    screenDesc.width = ctx.viewportWidth;
    screenDesc.height = ctx.viewportHeight;
    screenDesc.samples = 1;
    if (ProjectManager::IsProjectLoaded())
        screenDesc.samples = ProjectManager::GetActiveProject()->GetSettings().msaaSamples;

    screenDesc.colorAttachments = { { FramebufferTextureFormat::RGBA16F } };
    screenDesc.hasDepth = true;
    screenDesc.depthAttachment = { FramebufferTextureFormat::Depth32F };
    m_ScreenFramebuffer = Framebuffer(screenDesc);

    FramebufferDesc intermediateDesc;
    intermediateDesc.width = ctx.viewportWidth;
    intermediateDesc.height = ctx.viewportHeight;
    intermediateDesc.colorAttachments = { { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear } };
    intermediateDesc.hasDepth = false;
    m_IntermediateFramebuffer = Framebuffer(intermediateDesc);

    frame.registry.Register(RenderTargetID::ScreenTexture, { RenderResourceType::Texture, m_IntermediateFramebuffer.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::ScreenBuffer, { RenderResourceType::Framebuffer, m_ScreenFramebuffer.GetID() });
    frame.registry.Register(RenderTargetID::IntermediateBuffer, { RenderResourceType::Framebuffer, m_IntermediateFramebuffer.GetID() });
}

void LightingPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_ScreenFramebuffer.GetWidth() == width && m_ScreenFramebuffer.GetHeight() == height)
        return;

    m_ScreenFramebuffer.Resize(width, height);
    m_IntermediateFramebuffer.Resize(width, height);

    frame.registry.Register(RenderTargetID::ScreenTexture, { RenderResourceType::Texture, m_IntermediateFramebuffer.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::ScreenBuffer, { RenderResourceType::Framebuffer, m_ScreenFramebuffer.GetID() });
    frame.registry.Register(RenderTargetID::IntermediateBuffer, { RenderResourceType::Framebuffer, m_IntermediateFramebuffer.GetID() });
}

void LightingPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    auto& staticCommands = frame.opaqueCommands;
    auto& skeletalCommands = frame.skeletalOpaqueCommands;
    auto& resourceRegistry = frame.registry;
    auto& state = frame.stateCache;

    const float currentTime = static_cast<float>(Time::GetCurrentTime());

    GLuint i_DirectionalShadowMap = resourceRegistry.GetID(RenderTargetID::DirectionalShadowMap);
    GLuint i_PointShadowMap = resourceRegistry.GetID(RenderTargetID::PointShadowMap);
    GLuint i_SpotShadowMap = resourceRegistry.GetID(RenderTargetID::SpotShadowMap);
    GLuint i_SSAO = resourceRegistry.GetID(RenderTargetID::SSAOTexture);
    GLuint i_ContactShadow = resourceRegistry.GetID(RenderTargetID::ContactShadowTexture);

    uint32_t targetSamples = 1;
    if (ProjectManager::IsProjectLoaded())
        targetSamples = ProjectManager::GetActiveProject()->GetSettings().msaaSamples;

    if (m_ScreenFramebuffer.GetSamples() != targetSamples)
    {
        m_ScreenFramebuffer.SetSamples(targetSamples);
        resourceRegistry.Register(RenderTargetID::ScreenBuffer, { RenderResourceType::Framebuffer, m_ScreenFramebuffer.GetID() });
    }

    GLuint gbufferID = resourceRegistry.GetID(RenderTargetID::GBuffer);
    bool useDepthPrepass = (targetSamples == 1) && !ctx.wireframe && (gbufferID != 0);

    if (useDepthPrepass)
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, gbufferID);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_ScreenFramebuffer.GetID());
        glBlitFramebuffer(
            0, 0, ctx.viewportWidth, ctx.viewportHeight,
            0, 0, ctx.viewportWidth, ctx.viewportHeight,
            GL_DEPTH_BUFFER_BIT, GL_NEAREST
        );

        m_ScreenFramebuffer.BindViewport();
        state.SetDepthTest(true);
        glDepthFunc(GL_LEQUAL);
        state.SetDepthWrite(false);
        state.SetBlend(false);
        state.SetCullMode(CullMode::Back);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    else
    {
        m_ScreenFramebuffer.BindViewport();
        state.SetDepthTest(true);
        glDepthFunc(GL_LESS);
        state.SetDepthWrite(true);
        state.SetBlend(false);
        state.SetCullMode(CullMode::Back);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }

    constexpr int DIR_SHADOW_MAP_SLOT = 6;
    constexpr int POINT_SHADOW_MAP_SLOT = 7;
    constexpr int SSAO_SLOT = 11;
    constexpr int ARM_MAP_SLOT = 12;
    constexpr int EMISSIVE_MAP_SLOT = 18;
    constexpr int SPOT_SHADOW_MAP_SLOT = 13;
    constexpr int CONTACT_SHADOW_SLOT = 17;
    constexpr int REFLECTION_PROBE_SLOT = 28;

    auto& env = *ctx.environment;
    auto& skybox = env.GetSkybox();

    GLuint screenTexID = resourceRegistry.GetID(RenderTargetID::ScreenTexture);
    GLuint depthTexID = resourceRegistry.GetID(RenderTargetID::DepthTexture);
    GLuint normalTexID = resourceRegistry.GetID(RenderTargetID::NormalTexture);

    auto BindGlobalTextures = [&]() {
        glBindTextureUnit(DIR_SHADOW_MAP_SLOT, i_DirectionalShadowMap);
        glBindTextureUnit(POINT_SHADOW_MAP_SLOT, i_PointShadowMap);
        glBindTextureUnit(SPOT_SHADOW_MAP_SLOT, i_SpotShadowMap);
        glBindTextureUnit(8, skybox.GetIrradianceMap());
        glBindTextureUnit(9, skybox.GetPrefilterMap());
        glBindTextureUnit(10, skybox.GetBRDFLUTTexture());
        glBindTextureUnit(SSAO_SLOT, i_SSAO);
        glBindTextureUnit(CONTACT_SHADOW_SLOT, i_ContactShadow);
        glBindTextureUnit(REFLECTION_PROBE_SLOT, ReflectionProbeManager::Get().GetCubeArrayTexture());

        if (screenTexID != 0) glBindTextureUnit(14, screenTexID);
        if (depthTexID != 0) glBindTextureUnit(15, depthTexID);
        if (normalTexID != 0) glBindTextureUnit(16, normalTexID);
    };

    auto ApplyGlobalUniforms = [&](Shader& shader) {
        shader.setInt("shadowMap", DIR_SHADOW_MAP_SLOT);
        shader.setInt("pointShadowMap", POINT_SHADOW_MAP_SLOT);
        shader.setInt("spotShadowMap", SPOT_SHADOW_MAP_SLOT);

        shader.setInt("irradianceMap", 8);
        shader.setInt("prefilterMap", 9);
        shader.setInt("brdfLUT", 10);
        shader.setFloat("iblIntensity", env.Lighting_IBLIntensity);
        shader.setBool("useIBL", env.Lighting_IBL);
        shader.setVec3("ambientColor", env.Lighting_AmbientColor);
        shader.setFloat("ambientIntensity", env.Lighting_AmbientIntensity);

        shader.setBool("useSSAO", ctx.environment->SSAO);
        shader.setInt("ssaoTexture", SSAO_SLOT);

        bool useContactShadows = ctx.environment->ContactShadows && (i_ContactShadow != 0);
        shader.setBool("useContactShadows", useContactShadows);
        shader.setInt("contactShadowTexture", CONTACT_SHADOW_SLOT);
        shader.setInt("reflectionProbeArray", REFLECTION_PROBE_SLOT);

        if (screenTexID != 0) shader.setInt("u_EngineScreenTexture", 14);
        if (depthTexID != 0) shader.setInt("u_EngineDepthTexture", 15);
        if (normalTexID != 0) shader.setInt("u_EngineNormalTexture", 16);
    };

    auto BindGlobalTexturesAndUniforms = [&](Shader& shader) {
        shader.use();
        ApplyGlobalUniforms(shader);
        BindGlobalTextures();
    };

    std::vector<const Shader*> globalsApplied;
    globalsApplied.reserve(8);

    auto InitMaterialSamplerUniforms = [&](Shader& shader) {
        shader.setInt("albedoMap", 0);
        shader.setInt("normalMap", 1);
        shader.setInt("metallicMap", 2);
        shader.setInt("roughnessMap", 3);
        shader.setInt("aoMap", 4);
        shader.setInt("heightMap", 5);
        shader.setInt("armMap", ARM_MAP_SLOT);
        shader.setInt("emissiveMap", EMISSIVE_MAP_SLOT);
    };

    auto ApplyGlobalUniformsOnce = [&](Shader& shader, bool isDefaultShader) {
        if (std::find(globalsApplied.begin(), globalsApplied.end(), &shader) != globalsApplied.end())
            return;
        ApplyGlobalUniforms(shader);
        if (isDefaultShader)
            InitMaterialSamplerUniforms(shader);
        globalsApplied.push_back(&shader);
    };

    auto SetRenderModes = [&](const ShaderAsset* custom) {
        const bool wantBlend = custom && custom->renderModes.hasBlendMode;
        state.SetBlend(wantBlend, wantBlend ? custom->renderModes.blendMode : BlendMode::Mix);
        state.SetDepthTest(!(custom && custom->renderModes.depthTestDisabled));
        state.SetDepthWrite((custom && custom->renderModes.depthDrawDisabled) ? false : !useDepthPrepass);
        state.SetWireframe(ctx.wireframe || (custom && custom->renderModes.wireframe));
    };

    auto BindMap = [&](uint32_t slot, bool isUsing, GLuint texID, unsigned int samplerID) {
        if (isUsing && texID != 0)
        {
            state.BindTexture2D(slot, texID);
            state.BindSampler(slot, samplerID);
        }
        else
        {
            state.BindSampler(slot, 0);
            state.BindTexture2D(slot, 0);
        }
    };

    auto SetupMaterial = [&](const GPUMaterial& mat) {
        mat.BindUBO();
        BindMap(0, mat.usesAlbedoMap, mat.albedoTexID, mat.samplerID);
        BindMap(1, mat.usesNormalMap, mat.normalTexID, mat.samplerID);
        BindMap(2, mat.usesMetallicMap, mat.metallicTexID, mat.samplerID);
        BindMap(3, mat.usesRoughnessMap, mat.roughnessTexID, mat.samplerID);
        BindMap(4, mat.usesAOMap, mat.aoTexID, mat.samplerID);
        BindMap(5, mat.usesHeightMap, mat.heightTexID, mat.samplerID);
        BindMap(ARM_MAP_SLOT, mat.usesARMMap, mat.armTexID, mat.samplerID);
        BindMap(EMISSIVE_MAP_SLOT, mat.usesEmissiveMap, mat.emissiveTexID, mat.samplerID);
    };

    auto CleanupMaterialSamplers = [&]() {
        for (uint32_t slot = 0; slot < 6; ++slot)
            state.BindSampler(slot, 0);
        state.BindSampler(ARM_MAP_SLOT, 0);
        for (uint32_t slot = 18; slot < 28; ++slot)
        {
            state.BindSampler(slot, 0);
            state.BindTexture2D(slot, 0);
        }
    };

    auto RenderOpaqueList = [&](const auto& commands, Shader& defaultShader, auto skeletalTag)
    {
        constexpr bool kSkeletal = decltype(skeletalTag)::value;
        RV_PROFILE_GPU(kSkeletal ? "Lighting / Skeletal Mesh" : "Lighting / Static Mesh");

        if constexpr (!kSkeletal)
        {
            struct InstancedBatch
            {
                const RenderCommand* cmd;
                uint32_t instanceOffset;
                uint32_t instanceCount;
            };
            static std::vector<InstancedBatch> s_InstancedBatches;
            static std::vector<const RenderCommand*> s_CustomCmds;

            frame.instanceScratch.clear();
            s_InstancedBatches.clear();
            s_CustomCmds.clear();

            for (const auto& command : commands)
            {
                if (!command.mesh || !command.material || command.indexCount == 0)
                    continue;

                const GPUMaterial& mat = *command.material;
                if (mat.customShaderSet && mat.customShaderSet->IsValid() && mat.customShaderSet->staticShader)
                {
                    s_CustomCmds.push_back(&command);
                    continue;
                }

                uint32_t idx = static_cast<uint32_t>(frame.instanceScratch.size());
                GPUInstanceData inst{};
                inst.model = command.worldMatrix;
                inst.normalMat4 = glm::mat4(command.normalMatrix);
                inst.entityId = command.entityId;
                inst.visibilityFade = command.visibilityFade;
                frame.instanceScratch.push_back(inst);

                if (!s_InstancedBatches.empty() && s_InstancedBatches.back().cmd->CanBatchWith(command))
                    s_InstancedBatches.back().instanceCount++;
                else
                    s_InstancedBatches.push_back({ &command, idx, 1 });
            }

            if (!s_InstancedBatches.empty())
            {
                frame.instanceBuffer.Upload(frame.instanceScratch);
                frame.instanceBuffer.Bind();

                defaultShader.use();
                ApplyGlobalUniformsOnce(defaultShader, true);
                defaultShader.setFloat("u_Time", currentTime);
                defaultShader.setInt("u_UseInstancing", 1);
                SetRenderModes(nullptr);

                const GPUMaterial* lastMaterial = nullptr;
                const GPUMesh* lastMesh = nullptr;

                for (const auto& batch : s_InstancedBatches)
                {
                    const auto& command = *batch.cmd;
                    const GPUMaterial& mat = *command.material;

                    state.SetCullMode(mat.data.cullMode);
                    if (&mat != lastMaterial)
                    {
                        SetupMaterial(mat);
                        lastMaterial = &mat;
                    }

                    if (command.mesh.get() != lastMesh)
                    {
                        command.mesh->Bind();
                        lastMesh = command.mesh.get();
                    }

                    defaultShader.setInt("u_InstanceOffset", static_cast<int>(batch.instanceOffset));
                    glDrawElementsInstanced(
                        GL_TRIANGLES,
                        command.indexCount,
                        GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(static_cast<uintptr_t>(command.indexOffset * sizeof(unsigned int))),
                        static_cast<GLsizei>(batch.instanceCount)
                    );
                    frame.stats.RecordDraw(command.indexCount, batch.instanceCount);
                    frame.stats.meshCount += batch.instanceCount;
                }

                defaultShader.setInt("u_UseInstancing", 0);
            }

            if (!s_CustomCmds.empty())
            {
                Shader* boundShader = nullptr;
                const GPUMaterial* lastMaterial = nullptr;
                const GPUMesh* lastMesh = nullptr;

                for (const RenderCommand* cmdPtr : s_CustomCmds)
                {
                    const auto& command = *cmdPtr;
                    const GPUMaterial& mat = *command.material;
                    Shader* shader = mat.customShaderSet->staticShader.get();
                    const ShaderAsset* customAsset = mat.customShaderAsset.get();

                    if (shader != boundShader)
                    {
                        shader->use();
                        ApplyGlobalUniformsOnce(*shader, false);
                        shader->setFloat("u_Time", currentTime);
                        boundShader = shader;
                        lastMaterial = nullptr;
                    }

                    SetRenderModes(customAsset);
                    CullMode cull = (customAsset && customAsset->renderModes.hasCullMode)
                        ? customAsset->renderModes.cullMode
                        : mat.data.cullMode;
                    state.SetCullMode(cull);

                    if (&mat != lastMaterial)
                    {
                        if (customAsset && customAsset->isLit)
                            shader->setBool("receiveShadows", mat.data.receiveShadows);
                        MaterialBinder::BindCustomUniforms(*shader, mat, 18, 28, true);
                        shader->setVec2("UVScale", mat.data.UVScale);
                        shader->setVec2("UVOffset", mat.data.UVOffset);
                        lastMaterial = &mat;
                    }

                    shader->setMat4("model", command.worldMatrix);
                    shader->setMat3("normalMatrix", command.normalMatrix);

                    if (command.mesh.get() != lastMesh)
                    {
                        command.mesh->Bind();
                        lastMesh = command.mesh.get();
                    }

                    glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(static_cast<uintptr_t>(command.indexOffset * sizeof(unsigned int))));
                    frame.stats.RecordDraw(command.indexCount);
                    frame.stats.meshCount++;

                    CleanupMaterialSamplers();
                    lastMaterial = nullptr;
                }
            }

            SetRenderModes(nullptr);
            return;
        }

        Shader* boundShader = nullptr;
        const GPUMaterial* lastMaterial = nullptr;
        const GPUMesh* lastMesh = nullptr;
        uint32_t lastSkeletonId = 0;
        GLint boneLoc = -1;

        for (size_t n = 0; n < commands.size(); ++n)
        {
            const auto& command = commands[n];
            if (!command.mesh || !command.material || command.mesh->indexCount == 0) continue;

            const GPUMaterial& mat = *command.material;
            Shader* customShader = nullptr;
            const ShaderAsset* customAsset = nullptr;
            if (mat.customShaderSet && mat.customShaderSet->IsValid())
            {
                customShader = mat.customShaderSet->skeletalShader.get();
                if (customShader)
                    customAsset = mat.customShaderAsset.get();
            }

            Shader* shader = customShader ? customShader : &defaultShader;
            if (shader != boundShader)
            {
                shader->use();
                ApplyGlobalUniformsOnce(*shader, customShader == nullptr);
                shader->setFloat("u_Time", currentTime);
                boneLoc = glGetUniformLocation(shader->ID, "u_BoneMatrices");
                boundShader = shader;
                lastMaterial = nullptr;
                lastSkeletonId = 0;
            }

            SetRenderModes(customAsset);
            CullMode cull = (customAsset && customAsset->renderModes.hasCullMode)
                ? customAsset->renderModes.cullMode
                : mat.data.cullMode;
            state.SetCullMode(cull);

            if (&mat != lastMaterial)
            {
                if (customShader && customAsset)
                {
                    if (customAsset->isLit)
                        shader->setBool("receiveShadows", mat.data.receiveShadows);
                    MaterialBinder::BindCustomUniforms(*shader, mat, 18, 28, true);
                    shader->setVec2("UVScale", mat.data.UVScale);
                    shader->setVec2("UVOffset", mat.data.UVOffset);
                }
                else
                {
                    SetupMaterial(mat);
                }
                lastMaterial = &mat;
            }

            shader->setMat4("model", command.worldMatrix);
            shader->setMat3("normalMatrix", command.normalMatrix);

            if constexpr (kSkeletal)
            {
                if (boneLoc != -1 && command.boneMatrices && command.boneCount > 0 && command.skeletonSortId != lastSkeletonId)
                {
                    GLsizei uploadCount = static_cast<GLsizei>(std::min<size_t>(command.boneCount, MAX_BONES));
                    glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE, glm::value_ptr(command.boneMatrices[0]));
                    lastSkeletonId = command.skeletonSortId;
                }
            }

            if (command.mesh.get() != lastMesh)
            {
                command.mesh->Bind();
                lastMesh = command.mesh.get();
            }

            glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);
            frame.stats.RecordDraw(command.mesh->indexCount);
            frame.stats.skeletalMeshCount++;

            if (customShader)
            {
                CleanupMaterialSamplers();
                lastMaterial = nullptr;
            }
        }

        CleanupMaterialSamplers();
        SetRenderModes(nullptr);
    };

    bool isEditMode = (ctx.profile != RenderProfile::RUNTIME && ctx.scene && ctx.scene->GetState() == SceneState::EDIT);
    bool hasValidGBuffer = isEditMode || (ctx.environment && (ctx.environment->SSAO || ctx.environment->SSR || ctx.environment->SSGI || ctx.environment->ContactShadows));
    GLuint albedoTexID = resourceRegistry.GetID(RenderTargetID::AlbedoTexture);
    GLuint roughnessTexID = resourceRegistry.GetID(RenderTargetID::RoughnessTexture);
    GLuint metallicTexID = resourceRegistry.GetID(RenderTargetID::MetallicTexture);
    bool useTerrainDeferred = !frame.terrainCommands.empty() && ctx.camera && useDepthPrepass && hasValidGBuffer
        && albedoTexID != 0 && normalTexID != 0 && roughnessTexID != 0 && metallicTexID != 0 && depthTexID != 0;

    DeferredTerrainStyles terrainStyles;
    const GLuint terrainEntityTexture = useTerrainDeferred ? resourceRegistry.GetID(RenderTargetID::EntityTexture) : 0;
    if (useTerrainDeferred)
        useTerrainDeferred = terrainStyles.Collect(frame.terrainCommands, terrainEntityTexture);

    if (useTerrainDeferred)
    {
        RV_PROFILE_GPU("Lighting / Terrain (Deferred)");
        state.SetDepthTest(false);
        state.SetDepthWrite(false);
        state.SetBlend(false);
        state.SetCullMode(CullMode::Back);
        state.SetWireframe(false);

        const bool hasToon = terrainStyles.count != 0;
        Shader& deferredTerrainShader = ShaderManager::Get(hasToon ? "TerrainDeferredToon" : "TerrainDeferredLighting");
        BindGlobalTexturesAndUniforms(deferredTerrainShader);
        if (hasToon)
            terrainStyles.Bind(deferredTerrainShader, frame.terrainCommands.size() == 1);

        glBindTextureUnit(0, albedoTexID);
        glBindTextureUnit(1, normalTexID);
        glBindTextureUnit(2, roughnessTexID);
        glBindTextureUnit(3, metallicTexID);
        glBindTextureUnit(4, depthTexID);

        const TerrainBrushPreview& brush = TerrainCache::Get().GetBrushPreview();
        const bool showBrush = isEditMode && brush.active && terrainEntityTexture != 0;
        const bool needsEntity = showBrush || (hasToon && frame.terrainCommands.size() > 1);
        glBindSampler(5, 0);
        glBindTextureUnit(5, needsEntity ? terrainEntityTexture : 0);
        deferredTerrainShader.setBool("u_ShowBrushRing", showBrush);
        if (showBrush)
        {
            deferredTerrainShader.setUInt("u_BrushEntityID", static_cast<uint32_t>(brush.targetEntity));
            deferredTerrainShader.setVec3("u_BrushWorldPos", brush.worldPos);
            deferredTerrainShader.setFloat("u_BrushRadius", brush.radius);
            deferredTerrainShader.setFloat("u_BrushFalloff", brush.falloff);
            deferredTerrainShader.setVec4("u_BrushColor", brush.color);
        }

        Renderer::DrawFullScreenQuad();

        glBindTextureUnit(0, 0);
        glBindTextureUnit(1, 0);
        glBindTextureUnit(2, 0);
        glBindTextureUnit(3, 0);
        glBindTextureUnit(4, 0);
        glBindTextureUnit(5, 0);

        state.SetDepthTest(true);
        glDepthFunc(GL_LEQUAL);
    }

    if (!staticCommands.empty() || !skeletalCommands.empty())
    {
        glDisable(GL_STENCIL_TEST);
        if (ctx.wireframe)
            state.SetWireframe(true);
        BindGlobalTextures();

        if (!staticCommands.empty())
            RenderOpaqueList(staticCommands, ShaderManager::Get("PBR"), std::false_type{});

        if (!skeletalCommands.empty())
            RenderOpaqueList(skeletalCommands, ShaderManager::Get("PBR_Skeletal"), std::true_type{});
    }

    state.SetDepthWrite(true);
    glDepthFunc(GL_LESS);

    if (!frame.terrainCommands.empty() && ctx.camera)
    {
        state.SetDepthTest(true);
        glDepthFunc(useDepthPrepass ? GL_LEQUAL : GL_LESS);
        state.SetDepthWrite(!useDepthPrepass);
        state.SetBlend(false);
        glDisable(GL_STENCIL_TEST);
        state.SetCullMode(CullMode::Back);
        if (ctx.wireframe)
            state.SetWireframe(true);

        if (!useTerrainDeferred)
        {
            RV_PROFILE_GPU("Lighting / Terrain (Forward)");
            Shader* activeTerrainShader = nullptr;

            const TerrainBrushPreview& brush = TerrainCache::Get().GetBrushPreview();
            const bool isEditScene = (ctx.scene && ctx.scene->GetState() == SceneState::EDIT);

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
                command.lastDrawnPatchCount = static_cast<uint32_t>(instances.size());
                if (instances.empty())
                    continue;

                const bool toon = command.terrain->shadingMode == ShadingMode::Toon;
                const bool surfaceReady = TerrainCache::Get().PrepareSurfaceCache(
                    *gpu, *command.asset, *command.transform, *command.terrain);
                Shader& terrainShader = ShaderManager::Get(toon ? "TerrainToon" : "TerrainPBR");
                if (activeTerrainShader != &terrainShader)
                {
                    BindGlobalTexturesAndUniforms(terrainShader);
                    terrainShader.setBool("u_UseTerrainGBuffer", false);
                    activeTerrainShader = &terrainShader;
                }
                else
                    terrainShader.use(); // A cache dispatch may have switched programs.
                TerrainCache::BindSurfaceCache(terrainShader, *gpu, surfaceReady);
                if (toon)
                {
                    terrainShader.setVec4("u_ToonShade", TerrainToonShade(*command.terrain));
                    terrainShader.setVec4("u_ToonControls", TerrainToonControls(*command.terrain));
                }
                terrainShader.setBool("receiveShadows", command.terrain->receiveShadows);

                bool showBrush = isEditScene && brush.active && brush.targetEntity == static_cast<entt::entity>(command.entityId);
                terrainShader.setBool("u_ShowBrushRing", showBrush);
                if (showBrush)
                {
                    terrainShader.setVec3("u_BrushWorldPos", brush.worldPos);
                    terrainShader.setFloat("u_BrushRadius", brush.radius);
                    terrainShader.setFloat("u_BrushFalloff", brush.falloff);
                    terrainShader.setVec4("u_BrushColor", brush.color);
                }

                TerrainCache::Get().BindTerrainUniformsAndTextures(
                    terrainShader,
                    *gpu,
                    *command.asset,
                    *command.transform,
                    *command.terrain,
                    ctx.camera->Position,
                    true
                );
                TerrainCache::Get().DrawInstancedPatches(instances);
                TerrainCache::UnbindTerrainTextures(true);
            }
        }

        bool hasAnyTrees = false;
        bool hasAnyGrass = false;
        for (const auto& command : frame.terrainCommands)
        {
            if (!command.asset || !command.terrain || !command.transform)
                continue;
            if (command.terrain->drawTrees && !command.asset->GetTreeInstances().empty())
                hasAnyTrees = true;
            if (command.terrain->drawGrass && !command.asset->GetGrassPrototypes().empty())
                hasAnyGrass = true;
        }

        if (hasAnyTrees)
        {
            RV_PROFILE_GPU("Lighting / Trees");
            BindGlobalTextures();
            // Geometry already resolved alpha coverage. Early tests require read-only depth.
            if (useDepthPrepass)
                glDepthFunc(GL_EQUAL);
            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform)
                    continue;
                if (!command.terrain->drawTrees || command.asset->GetTreeInstances().empty())
                    continue;
                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;
                TerrainCache::Get().RenderTreesPBR(ApplyGlobalUniforms, *gpu, *command.asset, *command.transform, *command.terrain, *ctx.camera, frame.stats, useDepthPrepass);
            }
            if (useDepthPrepass)
                glDepthFunc(GL_LEQUAL);
        }

        if (hasAnyGrass)
        {
            RV_PROFILE_GPU("Lighting / Grass");
            Shader& grassShader = ShaderManager::Get("GrassPBR");
            BindGlobalTexturesAndUniforms(grassShader);
            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform)
                    continue;
                if (!command.terrain->drawGrass || command.asset->GetGrassPrototypes().empty())
                    continue;
                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;
                TerrainCache::Get().RenderGrassPBR(grassShader, *gpu, *command.asset, *command.terrain, BindGlobalTexturesAndUniforms);
            }
        }

        state.Reset();
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LESS);
    }

    if (Impostors::HasDraws())
    {
        RV_PROFILE_GPU("Lighting / Impostors");
        glDisable(GL_STENCIL_TEST);
        state.SetDepthTest(true);
        state.SetDepthWrite(!useDepthPrepass);
        glDepthFunc(useDepthPrepass ? GL_LEQUAL : GL_LESS);
        state.SetBlend(false);
        for (auto group : Impostors::groups)
        {
            if (!Impostors::HasDraws(group)) continue;
            auto& shader = ShaderManager::Get(group == Impostors::Group::Fast ? "ImpostorLightingFast" :
                group == Impostors::Group::Parallax ? "ImpostorLightingParallax" : "ImpostorLighting");
            BindGlobalTexturesAndUniforms(shader);
            state.SetWireframe(ctx.wireframe);
            shader.use();
            shader.setInt("u_CardWireframe", ctx.wireframe ? 1 : 0);
            Impostors::Draw(shader, frame, true, group);
        }
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LESS);
    }
    if (ctx.wireframe)
        state.SetWireframe(false);

    state.SetCullMode(CullMode::Back);
}
