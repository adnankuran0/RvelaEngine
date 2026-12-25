#include "rvelapch.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUMaterial.h"
#include "Core/Profiler.h"
#include "GeometryPass.h"
#include "Renderer/Impostors.h"
#include "Renderer/Camera.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TerrainCache.h"
#include "Renderer/MaterialBinder.h"
#include "Core/Time.h"
#include "Scene/Scene.h"
#include "Scene/Environment.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "UI/UISystem.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <type_traits>

using namespace rv;

namespace {

uint32_t PrevPow2(uint32_t v)
{
    if (v <= 1u) return 1u;
    uint32_t p = 1u;
    while ((p << 1u) <= v)
        p <<= 1u;
    return p;
}

}

GeometryPass::~GeometryPass()
{
    if (m_HiZTexture != 0)
    {
        glDeleteTextures(1, &m_HiZTexture);
        m_HiZTexture = 0;
    }
}

void GeometryPass::BuildHiZPyramid(GLuint depthTex, uint32_t depthWidth, uint32_t depthHeight)
{
    if (depthTex == 0 || depthWidth == 0 || depthHeight == 0)
        return;

    const uint32_t targetW = std::min<uint32_t>(512u, PrevPow2(std::max<uint32_t>(1u, depthWidth / 2u)));
    const uint32_t targetH = std::min<uint32_t>(512u, PrevPow2(std::max<uint32_t>(1u, depthHeight / 2u)));

    if (m_HiZTexture == 0 || m_HiZWidth != targetW || m_HiZHeight != targetH)
    {
        if (m_HiZTexture != 0)
        {
            glDeleteTextures(1, &m_HiZTexture);
            m_HiZTexture = 0;
        }
        m_HiZMipCount = 1 + static_cast<int>(std::floor(std::log2(static_cast<float>(std::max(targetW, targetH)))));
        glCreateTextures(GL_TEXTURE_2D, 1, &m_HiZTexture);
        glTextureStorage2D(m_HiZTexture, m_HiZMipCount, GL_R32F, static_cast<GLsizei>(targetW), static_cast<GLsizei>(targetH));
        glTextureParameteri(m_HiZTexture, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
        glTextureParameteri(m_HiZTexture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameteri(m_HiZTexture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(m_HiZTexture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_HiZWidth = targetW;
        m_HiZHeight = targetH;
    }

    Shader& hizShader = ShaderManager::Get("HiZBuild");
    if (!hizShader.ID)
        return;

    hizShader.use();
    const GLint locSrcSize = hizShader.GetUniformLocation("u_SrcSize");
    const GLint locDstSize = hizShader.GetUniformLocation("u_DstSize");

    glBindSampler(0, 0);
    glBindTextureUnit(0, depthTex);
    glBindImageTexture(0, m_HiZTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
    if (locSrcSize != -1) glUniform2i(locSrcSize, static_cast<GLint>(depthWidth), static_cast<GLint>(depthHeight));
    if (locDstSize != -1) glUniform2i(locDstSize, static_cast<GLint>(m_HiZWidth), static_cast<GLint>(m_HiZHeight));
    hizShader.setInt("u_IsFirstPass", 1);
    hizShader.dispatch((m_HiZWidth + 7u) / 8u, (m_HiZHeight + 7u) / 8u, 1u);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    glBindTextureUnit(0, 0);

    hizShader.setInt("u_IsFirstPass", 0);
    uint32_t srcW = m_HiZWidth;
    uint32_t srcH = m_HiZHeight;
    for (int mip = 1; mip < m_HiZMipCount; ++mip)
    {
        const uint32_t dstW = std::max(1u, srcW >> 1u);
        const uint32_t dstH = std::max(1u, srcH >> 1u);
        glBindImageTexture(1, m_HiZTexture, mip - 1, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(0, m_HiZTexture, mip, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
        if (locSrcSize != -1) glUniform2i(locSrcSize, static_cast<GLint>(srcW), static_cast<GLint>(srcH));
        if (locDstSize != -1) glUniform2i(locDstSize, static_cast<GLint>(dstW), static_cast<GLint>(dstH));
        hizShader.dispatch((dstW + 7u) / 8u, (dstH + 7u) / 8u, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        srcW = dstW;
        srcH = dstH;
    }

    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
    glBindImageTexture(1, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
}

void GeometryPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = ctx.viewportWidth;
    desc.height = ctx.viewportHeight;
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGB16F, FramebufferFilterMode::Nearest }, // Normal
        { FramebufferTextureFormat::R8,     FramebufferFilterMode::Nearest }, // Roughness
        { FramebufferTextureFormat::R8,     FramebufferFilterMode::Nearest }, // Metallic
        { FramebufferTextureFormat::R32UI,  FramebufferFilterMode::Nearest }, // EntityID
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Nearest }, // Terrain Albedo + AO
        { FramebufferTextureFormat::R8,     FramebufferFilterMode::Nearest },
    };
    desc.hasDepth = true;
    desc.depthAttachment = { FramebufferTextureFormat::Depth32F };

    m_GBuffer = Framebuffer(desc);

    frame.registry.Register(RenderTargetID::DepthTexture, { RenderResourceType::Texture, m_GBuffer.GetDepthAttachment() });
    frame.registry.Register(RenderTargetID::NormalTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::RoughnessTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(1) });
    frame.registry.Register(RenderTargetID::MetallicTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(2) });
    frame.registry.Register(RenderTargetID::EntityTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(3) });
    frame.registry.Register(RenderTargetID::AlbedoTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(4) });
    frame.registry.Register(RenderTargetID::SSSTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(5) });
    frame.registry.Register(RenderTargetID::GBuffer, { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
    frame.registry.Register(RenderTargetID::EntityBuffer, { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
}

void GeometryPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_GBuffer.GetWidth() == width && m_GBuffer.GetHeight() == height)
        return;

    m_GBuffer.Resize(width, height);
    frame.registry.Register(RenderTargetID::DepthTexture, { RenderResourceType::Texture, m_GBuffer.GetDepthAttachment() });
    frame.registry.Register(RenderTargetID::NormalTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::RoughnessTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(1) });
    frame.registry.Register(RenderTargetID::MetallicTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(2) });
    frame.registry.Register(RenderTargetID::EntityTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(3) });
    frame.registry.Register(RenderTargetID::AlbedoTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(4) });
    frame.registry.Register(RenderTargetID::SSSTexture, { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(5) });
    frame.registry.Register(RenderTargetID::GBuffer, { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
    frame.registry.Register(RenderTargetID::EntityBuffer, { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
}

void GeometryPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    Impostors::Prepare(ctx, frame);
    auto& staticCommands = frame.opaqueCommands;
    auto& skeletalCommands = frame.skeletalOpaqueCommands;
    auto& transparentCommands = frame.transparentCommands;
    auto& skeletalTransparentCommands = frame.skeletalTransparentCommands;

    const float currentTime = static_cast<float>(Time::GetCurrentTime());

    bool hasSSS = false;
    auto checkSSS = [&](const auto& cmds) {
        for (const auto& cmd : cmds)
        {
            if (!cmd.mesh || !cmd.material)
                continue;
            const auto& matData = cmd.material->data;
            if (matData.subsurfScatterEnabled && matData.subsurfScatterStrength > 0.001f)
            {
                hasSSS = true;
                return;
            }
        }
    };
    checkSSS(staticCommands);
    if (!hasSSS)
        checkSSS(skeletalCommands);
    frame.hasSubsurfaceScattering = hasSSS;

    bool isEditMode = (ctx.profile != RenderProfile::RUNTIME && ctx.scene && ctx.scene->GetState() == SceneState::EDIT);
    bool needsGBuffer = isEditMode || hasSSS;
    if (!needsGBuffer && ctx.environment)
    {
        needsGBuffer = ctx.environment->SSAO ||
            ctx.environment->SSR ||
            ctx.environment->SSGI ||
            ctx.environment->ContactShadows;
    }

    m_GBuffer.BindViewport();
    GLuint clearEntityID = 0;
    GLfloat clearAlbedoAO[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    GLfloat clearSSS = 0.0f;
    if (needsGBuffer)
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    else
        glClear(GL_DEPTH_BUFFER_BIT);
    glClearBufferuiv(GL_COLOR, 3, &clearEntityID);
    glClearBufferfv(GL_COLOR, 4, clearAlbedoAO);
    glClearBufferfv(GL_COLOR, 5, &clearSSS);

    GLenum gbufferMesh[6] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3, GL_NONE, GL_COLOR_ATTACHMENT5 };
    GLenum gbuffer4[4] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3 };
    GLenum gbuffer5[5] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3, GL_COLOR_ATTACHMENT4 };
    glDrawBuffers(6, gbufferMesh);

    if (!needsGBuffer)
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

    auto& state = frame.stateCache;

    auto BindSlot = [&](uint32_t slot, bool use, GLuint texID, unsigned int samplerID) {
        if (use && texID != 0)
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

    auto InitGBufferSamplerUniforms = [](Shader& shader) {
        shader.setInt("albedoMap", 0);
        shader.setInt("roughnessMap", 1);
        shader.setInt("metallicMap", 2);
        shader.setInt("normalMap", 3);
        shader.setInt("heightMap", 5);
        shader.setInt("subsurfScatterMap", 6);
    };

    auto BindMaterialGBuffer = [&](const GPUMaterial& mat) {
        mat.BindUBO();
        BindSlot(0, mat.usesAlbedoMap, mat.albedoTexID, mat.samplerID);
        BindSlot(1, mat.usesRoughnessMap, mat.roughnessTexID, mat.samplerID);
        BindSlot(2, mat.usesMetallicMap, mat.metallicTexID, mat.samplerID);
        BindSlot(3, mat.usesNormalMap, mat.normalTexID, mat.samplerID);
        BindSlot(5, mat.usesHeightMap, mat.heightTexID, mat.samplerID);
        BindSlot(6, mat.usesSubsurfScatterMap, mat.subsurfScatterTexID, mat.samplerID);
    };

    auto BindMaterialPicking = [&](Shader& shader, const GPUMaterial& mat) {
        const auto& d = mat.data;
        shader.setInt("transparencyMode", static_cast<int>(d.transparencyMode));
        shader.setFloat("alphaCutoff", d.alphaCutoff);
        shader.setVec4("albedoColor", d.albedoColor);
        shader.setVec2("UVScale", d.UVScale);
        shader.setVec2("UVOffset", d.UVOffset);

        shader.setBool("useAlbedoMap", mat.usesAlbedoMap);
        if (mat.usesAlbedoMap) shader.setInt("albedoMap", 0);
        BindSlot(0, mat.usesAlbedoMap, mat.albedoTexID, mat.samplerID);
    };

    auto RenderGBufferList = [&](const auto& commands, Shader& defaultShader, auto skeletalTag)
    {
        constexpr bool kSkeletal = decltype(skeletalTag)::value;
        RV_PROFILE_GPU(kSkeletal ? "Geometry / Skeletal Mesh" : "Geometry / Static Mesh");

        // Pre-upload all visible static default-shader instances in a single SSBO upload
        struct InstancedBatch
        {
            const RenderCommand* cmd;
            uint32_t instanceOffset;
            uint32_t instanceCount;
        };
        static std::vector<InstancedBatch> s_InstancedBatches;
        static std::vector<const RenderCommand*> s_CustomCmds;

        if constexpr (!kSkeletal)
        {
            frame.instanceScratch.clear();
            s_InstancedBatches.clear();
            s_CustomCmds.clear();

            for (const auto& command : commands)
            {
                if (!command.mesh || !command.material || command.indexCount == 0)
                    continue;

                const GPUMaterial& mat = *command.material;
                if (mat.customShaderSet && mat.customShaderSet->IsValid() && mat.customShaderSet->gBufferShader)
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
                {
                    s_InstancedBatches.back().instanceCount++;
                }
                else
                {
                    s_InstancedBatches.push_back({ &command, idx, 1 });
                }
            }

            if (!s_InstancedBatches.empty())
            {
                frame.instanceBuffer.Upload(frame.instanceScratch);
                frame.instanceBuffer.Bind();

                defaultShader.use();
                defaultShader.setInt("u_UseInstancing", 1);
                if (needsGBuffer)
                    InitGBufferSamplerUniforms(defaultShader);

                const GPUMaterial* lastMaterial = nullptr;
                const GPUMesh* lastMesh = nullptr;

                for (const auto& batch : s_InstancedBatches)
                {
                    const auto& command = *batch.cmd;
                    const GPUMaterial& mat = *command.material;

                    state.SetCullMode(mat.data.cullMode);
                    if (&mat != lastMaterial)
                    {
                        if (needsGBuffer)
                            BindMaterialGBuffer(mat);
                        else
                            mat.BindUBO();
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
                    Shader* shader = mat.customShaderSet->gBufferShader.get();

                    if (shader != boundShader)
                    {
                        shader->use();
                        boundShader = shader;
                        lastMaterial = nullptr;
                        if (needsGBuffer)
                            shader->setFloat("u_Time", currentTime);
                    }

                    CullMode cull = (mat.customShaderAsset && mat.customShaderAsset->renderModes.hasCullMode)
                        ? mat.customShaderAsset->renderModes.cullMode
                        : mat.data.cullMode;
                    state.SetCullMode(cull);

                    shader->setMat4("model", command.worldMatrix);
                    shader->setFloat("u_VisibilityFade", command.visibilityFade);
                    shader->setUInt("u_EntityID", command.entityId);

                    if (needsGBuffer)
                    {
                        shader->setMat3("normalMatrix", command.normalMatrix);
                        if (&mat != lastMaterial)
                        {
                            shader->setVec2("UVScale", mat.data.UVScale);
                            shader->setVec2("UVOffset", mat.data.UVOffset);
                            MaterialBinder::BindCustomUniforms(*shader, mat, 18, 28, false);
                            lastMaterial = &mat;
                        }
                    }

                    if (command.mesh.get() != lastMesh)
                    {
                        command.mesh->Bind();
                        lastMesh = command.mesh.get();
                    }

                    glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(static_cast<uintptr_t>(command.indexOffset * sizeof(unsigned int))));
                    frame.stats.RecordDraw(command.indexCount);
                }
            }

            for (uint32_t s = 0; s < 7; ++s)
            {
                state.BindSampler(s, 0);
                state.BindTexture2D(s, 0);
            }
            return;
        }

        Shader* boundShader = nullptr;
        const GPUMaterial* lastMaterial = nullptr;
        const GPUMesh* lastMesh = nullptr;
        uint32_t lastSkeletonId = 0;
        GLint boneLoc = -1;
        bool haveFade = false;
        float lastFade = 0.0f;
        bool haveEntity = false;
        uint32_t lastEntity = 0;

        for (const auto& command : commands)
        {
            if (!command.mesh || !command.material)
                continue;
            if (command.mesh->indexCount == 0) continue;

            const GPUMaterial& mat = *command.material;
            Shader* customShader = nullptr;
            if (mat.customShaderSet && mat.customShaderSet->IsValid())
                customShader = mat.customShaderSet->skeletalGBufferShader.get();

            Shader* shader = customShader ? customShader : &defaultShader;
            if (shader != boundShader)
            {
                shader->use();
                boundShader = shader;
                lastMaterial = nullptr;
                lastSkeletonId = 0;
                haveFade = false;
                haveEntity = false;

                if (needsGBuffer)
                {
                    if (customShader) shader->setFloat("u_Time", currentTime);
                    else InitGBufferSamplerUniforms(*shader);
                }
                boneLoc = glGetUniformLocation(shader->ID, "u_BoneMatrices");
            }

            CullMode cull = (customShader && mat.customShaderAsset && mat.customShaderAsset->renderModes.hasCullMode)
                ? mat.customShaderAsset->renderModes.cullMode
                : mat.data.cullMode;
            state.SetCullMode(cull);

            shader->setMat4("model", command.worldMatrix);

            if (!haveFade || command.visibilityFade != lastFade)
            {
                shader->setFloat("u_VisibilityFade", command.visibilityFade);
                lastFade = command.visibilityFade;
                haveFade = true;
            }

            if (!haveEntity || command.entityId != lastEntity)
            {
                shader->setUInt("u_EntityID", command.entityId);
                lastEntity = command.entityId;
                haveEntity = true;
            }

            if constexpr (kSkeletal)
            {
                if (boneLoc != -1 && command.boneMatrices && command.boneCount > 0 && command.skeletonSortId != lastSkeletonId)
                {
                    GLsizei uploadCount = static_cast<GLsizei>(std::min<size_t>(command.boneCount, MAX_BONES));
                    glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE, glm::value_ptr(command.boneMatrices[0]));
                    lastSkeletonId = command.skeletonSortId;
                }
            }

            if (needsGBuffer)
            {
                shader->setMat3("normalMatrix", command.normalMatrix);

                if (&mat != lastMaterial)
                {
                    if (customShader)
                    {
                        shader->setVec2("UVScale", mat.data.UVScale);
                        shader->setVec2("UVOffset", mat.data.UVOffset);
                        MaterialBinder::BindCustomUniforms(*shader, mat, 18, 28, false);
                    }
                    else
                    {
                        BindMaterialGBuffer(mat);
                    }
                    lastMaterial = &mat;
                }
            }
            else if (!customShader && &mat != lastMaterial)
            {
                mat.BindUBO();
                lastMaterial = &mat;
            }

            if (command.mesh.get() != lastMesh)
            {
                command.mesh->Bind();
                lastMesh = command.mesh.get();
            }

            glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);
            frame.stats.RecordDraw(command.mesh->indexCount);
        }

        for (uint32_t s = 0; s < 7; ++s)
        {
            state.BindSampler(s, 0);
            state.BindTexture2D(s, 0);
        }
    };

    if (!staticCommands.empty())
        RenderGBufferList(staticCommands, ShaderManager::Get("Geometry"), std::false_type{});

    if (!skeletalCommands.empty())
        RenderGBufferList(skeletalCommands, ShaderManager::Get("Geometry_Skeletal"), std::true_type{});

    if (!frame.terrainCommands.empty() && ctx.camera)
    {
        if (needsGBuffer)
            glDrawBuffers(5, gbuffer5);

        Shader& terrainEarlyZShader = ShaderManager::Get("TerrainGeometry_EarlyZ");
        Shader& terrainHoleShader = ShaderManager::Get("TerrainGeometry");
        state.SetCullMode(CullMode::Back);

        std::vector<TerrainCDLODInstance> instances;
        instances.reserve(256);

        for (const auto& command : frame.terrainCommands)
        {
            if (!command.asset || !command.terrain || !command.transform)
                continue;
            RV_PROFILE_GPU("Geometry / Terrain");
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
            if (instances.empty())
                continue;

            const bool surfaceReady = needsGBuffer && TerrainCache::Get().PrepareSurfaceCache(
                *gpu, *command.asset, *command.transform, *command.terrain);
            Shader& terrainShader = command.asset->HasAnyHoles() ? terrainHoleShader : terrainEarlyZShader;
            terrainShader.use();
            TerrainCache::BindSurfaceCache(terrainShader, *gpu, surfaceReady);

            command.lastDrawnPatchCount = static_cast<uint32_t>(instances.size());
            terrainShader.setUInt("u_EntityID", command.entityId);
            terrainShader.setBool("u_ReceiveShadows", command.terrain->receiveShadows);
            TerrainCache::Get().BindTerrainUniformsAndTextures(
                terrainShader,
                *gpu,
                *command.asset,
                *command.transform,
                *command.terrain,
                ctx.camera->Position,
                needsGBuffer
            );
            TerrainCache::Get().DrawInstancedPatches(instances);
            TerrainCache::UnbindTerrainTextures(needsGBuffer);
        }

        if (needsGBuffer)
            glDrawBuffers(4, gbuffer4);

        bool anyGrass = false;
        bool anyHiZ = false;
        for (const auto& command : frame.terrainCommands)
        {
            if (!command.asset || !command.terrain || !command.transform)
                continue;
            TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
            if (!gpu)
                continue;

            entt::entity ent = static_cast<entt::entity>(command.entityId);
            if (command.terrain->drawTrees && !command.asset->GetTreeInstances().empty())
            {
                RV_PROFILE_GPU("Geometry / Trees");
                TerrainCache::Get().RenderTreesGeometry(*gpu, *command.asset, *command.transform, *command.terrain, *ctx.camera, ent, needsGBuffer);
            }

            const bool visible = !command.worldAABB.IsValid() || ctx.camera->Intersects(command.worldAABB);
            const auto& grassProtos = command.asset->GetGrassPrototypes();
            if (!visible || !command.terrain->drawGrass || grassProtos.empty())
            {
                TerrainCache::Get().ClearGrassDispatch(*gpu);
                continue;
            }

            anyGrass = true;
            if (!anyHiZ)
            {
                for (const auto& proto : grassProtos)
                {
                    if (proto.hiZOcclusion)
                    {
                        anyHiZ = true;
                        break;
                    }
                }
            }
        }

        if (anyGrass)
        {
            const bool useHiZ = !ctx.wireframe && anyHiZ && ctx.viewportWidth > 0 && ctx.viewportHeight > 0;
            GLuint hizTex = 0;
            glm::ivec2 hizSize(0);
            int hizMaxMip = 0;

            if (useHiZ)
            {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_FRAMEBUFFER_BARRIER_BIT);
                RV_PROFILE_GPU("Geometry / Hi-Z Pyramid");
                BuildHiZPyramid(m_GBuffer.GetDepthAttachment(), ctx.viewportWidth, ctx.viewportHeight);
                if (m_HiZTexture != 0)
                {
                    hizTex = m_HiZTexture;
                    hizSize = glm::ivec2(static_cast<int>(m_HiZWidth), static_cast<int>(m_HiZHeight));
                    hizMaxMip = std::max(0, m_HiZMipCount - 1);
                }
            }

            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform)
                    continue;
                const bool visible = !command.worldAABB.IsValid() || ctx.camera->Intersects(command.worldAABB);
                if (!visible || !command.terrain->drawGrass || command.asset->GetGrassPrototypes().empty())
                    continue;
                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;
                RV_PROFILE_GPU("Geometry / Grass Cull");
                TerrainCache::Get().DispatchGrassForCamera(*gpu, *command.asset, *command.transform, *command.terrain, *ctx.camera, hizTex, hizSize, hizMaxMip);
            }

            if (useHiZ)
            {
                m_GBuffer.BindViewport();
                if (needsGBuffer)
                    glDrawBuffers(4, gbuffer4);
            }

            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform)
                    continue;
                const bool visible = !command.worldAABB.IsValid() || ctx.camera->Intersects(command.worldAABB);
                if (!visible || !command.terrain->drawGrass || command.asset->GetGrassPrototypes().empty())
                    continue;
                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;
                entt::entity ent = static_cast<entt::entity>(command.entityId);
                RV_PROFILE_GPU("Geometry / Grass");
                TerrainCache::Get().RenderGrassGeometry(*gpu, *command.asset, *command.terrain, ent, needsGBuffer);
            }
        }
        state.Reset();
    }

    if (Impostors::HasDraws())
    {
        RV_PROFILE_GPU("Geometry / Impostors");
        glDrawBuffers(4, gbuffer4);
        state.SetDepthTest(true);
        state.SetDepthWrite(true);
        glDepthFunc(GL_LESS);
        for (auto group : Impostors::groups)
        {
            if (!Impostors::HasDraws(group)) continue;
            auto& shader = ShaderManager::Get(group == Impostors::Group::Fast ? "ImpostorGeometryFast" :
                group == Impostors::Group::Parallax ? "ImpostorGeometryParallax" : "ImpostorGeometry");
            Impostors::Draw(shader, frame, false, group);
        }
    }

    if (isEditMode && (!transparentCommands.empty() || !skeletalTransparentCommands.empty()))
    {
        GLenum pickBuffer = GL_COLOR_ATTACHMENT3;
        glDrawBuffers(1, &pickBuffer);

        state.SetDepthTest(true);
        glDepthFunc(GL_LESS);
        state.SetDepthWrite(false);
        state.SetBlend(false);

        auto RenderPickingList = [&](const auto& commands, Shader& defaultShader, auto skeletalTag)
        {
            constexpr bool kSkeletal = decltype(skeletalTag)::value;

            Shader* boundShader = nullptr;
            const GPUMaterial* lastMaterial = nullptr;
            const GPUMesh* lastMesh = nullptr;
            GLint boneLoc = -1;

            for (const auto& command : commands)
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
                if (mat.customShaderSet && mat.customShaderSet->IsValid())
                {
                    customShader = kSkeletal ? mat.customShaderSet->skeletalEntityBufferShader.get()
                                             : mat.customShaderSet->entityBufferShader.get();
                }

                Shader* targetShader = customShader ? customShader : &defaultShader;
                if (targetShader != boundShader)
                {
                    targetShader->use();
                    boundShader = targetShader;
                    lastMaterial = nullptr;
                    if (customShader) targetShader->setFloat("u_Time", currentTime);
                    if constexpr (kSkeletal)
                        boneLoc = glGetUniformLocation(targetShader->ID, "u_BoneMatrices");
                }

                CullMode cull = (customShader && mat.customShaderAsset && mat.customShaderAsset->renderModes.hasCullMode)
                    ? mat.customShaderAsset->renderModes.cullMode
                    : mat.data.cullMode;
                state.SetCullMode(cull);

                targetShader->setMat4("model", command.worldMatrix);
                targetShader->setUInt("u_EntityID", command.entityId);

                if constexpr (kSkeletal)
                {
                    if (boneLoc != -1 && command.boneMatrices && command.boneCount > 0)
                    {
                        GLsizei uploadCount = static_cast<GLsizei>(std::min<size_t>(command.boneCount, MAX_BONES));
                        glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE, glm::value_ptr(command.boneMatrices[0]));
                    }
                }

                if (&mat != lastMaterial)
                {
                    if (customShader)
                    {
                        targetShader->setVec2("UVScale", mat.data.UVScale);
                        targetShader->setVec2("UVOffset", mat.data.UVOffset);
                        MaterialBinder::BindCustomUniforms(*targetShader, mat, 18, 28, false);
                    }
                    else
                    {
                        if constexpr (!kSkeletal)
                            targetShader->setInt("billboardMode", static_cast<int>(mat.data.billboardMode));
                        BindMaterialPicking(*targetShader, mat);
                    }
                    lastMaterial = &mat;
                }

                if (command.mesh.get() != lastMesh)
                {
                    command.mesh->Bind();
                    lastMesh = command.mesh.get();
                }

                if constexpr (kSkeletal)
                {
                    glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);
                    frame.stats.RecordDraw(command.mesh->indexCount);
                }
                else
                {
                    glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(static_cast<uintptr_t>(command.indexOffset * sizeof(unsigned int))));
                    frame.stats.RecordDraw(command.indexCount);
                }
            }

            state.BindSampler(0, 0);
            state.BindTexture2D(0, 0);
        };

        if (!transparentCommands.empty())
            RenderPickingList(transparentCommands, ShaderManager::Get("EntityBuffer"), std::false_type{});

        if (!skeletalTransparentCommands.empty())
            RenderPickingList(skeletalTransparentCommands, ShaderManager::Get("EntityBuffer_Skeletal"), std::true_type{});

        state.SetDepthWrite(true);
        GLenum allBuffers[4] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3 };
        glDrawBuffers(4, allBuffers);
    }

    if (ctx.scene)
    {
        GLenum drawBuffer = GL_COLOR_ATTACHMENT3;
        glDrawBuffers(1, &drawBuffer);
        ctx.scene->GetUISystem().RenderEntityIDs(ctx.scene, static_cast<float>(ctx.viewportWidth), static_cast<float>(ctx.viewportHeight), ctx.camera);
        GLenum allBuffers[4] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3 };
        glDrawBuffers(4, allBuffers);
    }

    if (!needsGBuffer)
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    state.SetCullMode(CullMode::Back);
}
