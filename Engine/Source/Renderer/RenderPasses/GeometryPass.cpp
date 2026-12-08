#include "rvelapch.h"
#include "GeometryPass.h"
#include "Renderer/Camera.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TextureCache.h"
#include "Renderer/TerrainCache.h"
#include "Asset/AssetManager.h"
#include "Core/Time.h"
#include "Scene/Scene.h"
#include "Scene/Environment.h"
#include "Scene/Components.h"
#include "UI/UISystem.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <tuple>
#include <type_traits>
#include <vector>

using namespace rv;

namespace
{
    struct DrawItem
    {
        ShaderAsset* custom;
        Shader* shader;
        uintptr_t shaderKey;
        uintptr_t materialKey;
        uintptr_t skeletonKey;
        uintptr_t meshKey;
        uint32_t index;
    };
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
    };
    desc.hasDepth = true;
    desc.depthAttachment = { FramebufferTextureFormat::Depth32F };

    m_GBuffer = Framebuffer(desc);

    frame.registry.Register("DepthTexture", { RenderResourceType::Texture, m_GBuffer.GetDepthAttachment() });
    frame.registry.Register("NormalTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(0) });
    frame.registry.Register("RoughnessTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(1) });
    frame.registry.Register("MetallicTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(2) });
    frame.registry.Register("EntityTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(3) });
    frame.registry.Register("GBuffer", { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
    frame.registry.Register("EntityBuffer", { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
}

void GeometryPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_GBuffer.GetWidth() == width && m_GBuffer.GetHeight() == height)
        return;

    m_GBuffer.Resize(width, height);
    frame.registry.Register("DepthTexture", { RenderResourceType::Texture, m_GBuffer.GetDepthAttachment() });
    frame.registry.Register("NormalTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(0) });
    frame.registry.Register("RoughnessTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(1) });
    frame.registry.Register("MetallicTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(2) });
    frame.registry.Register("EntityTexture", { RenderResourceType::Texture, m_GBuffer.GetColorAttachment(3) });
    frame.registry.Register("GBuffer", { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
    frame.registry.Register("EntityBuffer", { RenderResourceType::Framebuffer, m_GBuffer.GetID() });
}

void GeometryPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    auto& staticCommands = frame.opaqueCommands;
    auto& skeletalCommands = frame.skeletalOpaqueCommands;
    auto& transparentCommands = frame.transparentCommands;
    auto& skeletalTransparentCommands = frame.skeletalTransparentCommands;

    const float currentTime = static_cast<float>(Time::GetCurrentTime());

    bool isEditMode = (ctx.profile != RenderProfile::RUNTIME && ctx.scene && ctx.scene->GetState() == SceneState::EDIT);
    bool needsGBuffer = isEditMode;
    if (!needsGBuffer && ctx.environment)
    {
        needsGBuffer = ctx.environment->SSAO ||
            ctx.environment->SSR ||
            ctx.environment->SSGI ||
            ctx.environment->ContactShadows;
    }

    m_GBuffer.BindViewport();
    GLuint clearEntityID = 0;
    if (needsGBuffer)
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    else
    {
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    glClearBufferuiv(GL_COLOR, 3, &clearEntityID);

    if (!needsGBuffer)
    {
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    }

    int cullState = -1; // -1 unknown, 0 disabled, 1 back, 2 front
    auto SetCull = [&](CullMode mode) {
        int v = (mode == CullMode::Disabled) ? 0 : (mode == CullMode::Back ? 1 : 2);
        if (v == cullState) return;
        if (v == 0) {
            glDisable(GL_CULL_FACE);
        }
        else {
            if (cullState <= 0) glEnable(GL_CULL_FACE);
            glCullFace(v == 1 ? GL_BACK : GL_FRONT);
        }
        cullState = v;
        };

    uint32_t activeSlotMask = 0;

    auto BindSlot = [&](MaterialComponent* material, int slot, bool use, const auto& tex) {
        const uint32_t bit = 1u << slot;
        if (use)
        {
            TextureCache::Get().GetOrCreate(tex).Bind(slot);
            material->GetSampler().Bind(slot);
            activeSlotMask |= bit;
        }
        else if (activeSlotMask & bit)
        {
            glBindSampler(slot, 0);
            glBindTextureUnit(slot, 0);
            activeSlotMask &= ~bit;
        }
        };

    auto FlushSlots = [&]() {
        for (int slot = 0; slot < 8; ++slot)
        {
            if (activeSlotMask & (1u << slot))
            {
                glBindSampler(slot, 0);
                glBindTextureUnit(slot, 0);
            }
        }
        activeSlotMask = 0;
        };

    auto InitGBufferSamplerUniforms = [](Shader& shader) {
        shader.setInt("albedoMap", 0);
        shader.setInt("roughnessMap", 1);
        shader.setInt("metallicMap", 2);
        shader.setInt("normalMap", 3);
        shader.setInt("heightMap", 5);
        };

    auto BindMaterialGBuffer = [&](Shader& shader, MaterialComponent* material) {
        shader.setInt("billboardMode", static_cast<int>(material->GetBillboardMode()));
        shader.setVec2("UVScale", material->GetUVScale());
        shader.setVec2("UVOffset", material->GetUVOffset());
        shader.setBool("useTriplanar", material->GetUseTriplanar());
        shader.setBool("useWorldTriplanar", material->GetUseWorldTriplanar());
        shader.setFloat("triplanarSharpness", material->GetTriplanarSharpness());
        shader.setInt("transparencyMode", static_cast<int>(material->GetTransparencyMode()));
        shader.setFloat("alphaCutoff", material->GetAlphaCutoff());
        shader.setVec4("albedoColor", material->GetAlbedoColor());

        {
            auto&& tex = material->GetAlbedoTexture();
            bool use = material->IsUsingAlbedoMap() && tex;
            shader.setBool("useAlbedoMap", use);
            BindSlot(material, 0, use, tex);
        }
        {
            auto&& tex = material->GetRoughnessTexture();
            bool use = material->IsUsingRoughnessMap() && tex;
            shader.setBool("useRoughnessMap", use);
            if (!use) shader.setFloat("roughness", material->GetRoughness());
            BindSlot(material, 1, use, tex);
        }
        {
            auto&& tex = material->GetMetallicTexture();
            bool use = material->IsUsingMetallicMap() && tex;
            shader.setBool("useMetallicMap", use);
            if (!use) shader.setFloat("metallic", material->GetMetallic());
            BindSlot(material, 2, use, tex);
        }
        {
            auto&& tex = material->GetNormalTexture();
            bool use = material->IsUsingNormalMap() && tex;
            shader.setBool("useNormalMap", use);
            shader.setFloat("normalScale", material->GetNormalScale());
            BindSlot(material, 3, use, tex);
        }
        {
            auto&& tex = material->GetHeightTexture();
            bool use = material->IsUsingHeightMap() && tex;
            shader.setBool("useHeightMap", use);
            shader.setFloat("heightScale", material->GetHeightScale());
            shader.setBool("invertHeight", material->GetInvertHeight());
            BindSlot(material, 5, use, tex);
        }
        };

    auto BindMaterialPicking = [&](Shader& shader, MaterialComponent* material) {
        shader.setInt("transparencyMode", static_cast<int>(material->GetTransparencyMode()));
        shader.setFloat("alphaCutoff", material->GetAlphaCutoff());
        shader.setVec4("albedoColor", material->GetAlbedoColor());
        shader.setVec2("UVScale", material->GetUVScale());
        shader.setVec2("UVOffset", material->GetUVOffset());

        auto&& tex = material->GetAlbedoTexture();
        bool use = material->IsUsingAlbedoMap() && tex;
        shader.setBool("useAlbedoMap", use);
        if (use) shader.setInt("albedoMap", 0);
        BindSlot(material, 0, use, tex);
        };

    auto BindCustomShaderUniforms = [](Shader& shader, const MaterialInstance& inst, const ShaderAsset& shaderAsset) {
        int nextTextureSlot = 18;
        const auto& overrides = inst.GetCustomUniformOverrides();
        const auto& cached = inst.GetCachedCustomUniforms();

        for (const auto& uDef : shaderAsset.uniforms)
        {
            if (uDef.engineTexture != EngineTextureType::None)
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
                    val.textureUUID = uDef.textureUUID;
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
            case ShaderUniformType::Texture2D:
                shader.setInt(uDef.name, nextTextureSlot);
                if (val.textureUUID.IsValid())
                {
                    auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(val.textureUUID);
                    if (texAsset)
                    {
                        TextureCache::Get().GetOrCreate(texAsset).Bind(nextTextureSlot);
                    }
                    else
                    {
                        TextureCache::Get().GetWhiteTexture().Bind(nextTextureSlot);
                    }
                }
                else
                {
                    TextureCache::Get().GetWhiteTexture().Bind(nextTextureSlot);
                }

                if (uDef.hasCustomSampler)
                {
                    auto itSampler = shaderAsset.samplers.find(uDef.name);
                    if (itSampler != shaderAsset.samplers.end() && itSampler->second)
                    {
                        itSampler->second->Bind(nextTextureSlot);
                    }
                }
                nextTextureSlot++;
                break;
            }
        }
        };

    auto PtrKey = [](const auto& p) -> uintptr_t {
        return p ? reinterpret_cast<uintptr_t>(&*p) : uintptr_t(0);
        };

    static std::vector<DrawItem> s_DrawItems;

    auto RenderGBufferList = [&](auto& commands, Shader& defaultShader, auto skeletalTag)
        {
            constexpr bool kSkeletal = decltype(skeletalTag)::value;

            s_DrawItems.clear();
            s_DrawItems.reserve(commands.size());

            for (uint32_t i = 0; i < static_cast<uint32_t>(commands.size()); ++i)
            {
                auto& command = commands[i];
                if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;

                if constexpr (kSkeletal)
                {
                    if (command.mesh->worldAABB.IsValid() && !ctx.camera->Intersects(command.mesh->worldAABB)) continue;
                }
                else
                {
                    if (!ctx.camera->Intersects(command.mesh->worldAABB)) continue;
                }

                DrawItem item{};
                item.index = i;

                auto asset = command.material->GetInstance().GetCustomShaderAsset();
                if (asset && asset->IsValid())
                {
                    Shader* cs = kSkeletal ? asset->skeletalGBufferShader.get() : asset->gBufferShader.get();
                    if (cs)
                    {
                        item.custom = asset.get();
                        item.shader = cs;
                    }
                }
                item.shaderKey = reinterpret_cast<uintptr_t>(item.shader);
                item.materialKey = PtrKey(command.material);
                item.meshKey = PtrKey(command.mesh);
                if constexpr (kSkeletal)
                    item.skeletonKey = PtrKey(command.skeleton);

                s_DrawItems.push_back(item);
            }

            if (s_DrawItems.empty())
                return;

            std::sort(s_DrawItems.begin(), s_DrawItems.end(), [](const DrawItem& a, const DrawItem& b) {
                return std::tie(a.shaderKey, a.materialKey, a.skeletonKey, a.meshKey)
                    < std::tie(b.shaderKey, b.materialKey, b.skeletonKey, b.meshKey);
                });

            Shader* boundShader = nullptr;
            uintptr_t lastMaterialKey = 0;
            uintptr_t lastMeshKey = 0;
            uintptr_t lastSkeletonKey = 0;
            GLint boneLoc = -1;
            bool haveFade = false;
            float lastFade = 0.0f;
            bool haveEntity = false;
            uint32_t lastEntity = 0;

            for (const DrawItem& item : s_DrawItems)
            {
                auto& command = commands[item.index];
                ShaderAsset* custom = item.custom;
                Shader* shader = item.shader ? item.shader : &defaultShader;

                if (shader != boundShader)
                {
                    shader->use();
                    boundShader = shader;
                    lastMaterialKey = 0;
                    lastSkeletonKey = 0;
                    haveFade = false;
                    haveEntity = false;

                    if (needsGBuffer)
                    {
                        if (custom) shader->setFloat("u_Time", currentTime);
                        else        InitGBufferSamplerUniforms(*shader);
                    }
                    if constexpr (kSkeletal)
                        boneLoc = glGetUniformLocation(shader->ID, "u_BoneMatrices");
                }

                SetCull((custom && custom->renderModes.hasCullMode) ? custom->renderModes.cullMode
                    : command.material->GetCullMode());

                shader->setMat4("model", command.transform->GetWorldMatrix());

                if (!haveFade || command.visibilityFade != lastFade)
                {
                    shader->setFloat("u_VisibilityFade", command.visibilityFade);
                    lastFade = command.visibilityFade;
                    haveFade = true;
                }

                const uint32_t entity = static_cast<uint32_t>(command.entityID);
                if (!haveEntity || entity != lastEntity)
                {
                    shader->setUInt("u_EntityID", entity);
                    lastEntity = entity;
                    haveEntity = true;
                }

                if constexpr (kSkeletal)
                {
                    if (boneLoc != -1 && command.skeleton && !command.skeleton->skinningPalette.empty()
                        && item.skeletonKey != lastSkeletonKey)
                    {
                        GLsizei uploadCount = static_cast<GLsizei>(std::min(command.skeleton->skinningPalette.size(), MAX_BONES));
                        glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE,
                            glm::value_ptr(command.skeleton->skinningPalette[0]));
                        lastSkeletonKey = item.skeletonKey;
                    }
                }

                if (needsGBuffer)
                {
                    shader->setMat3("normalMatrix", command.transform->GetNormalMatrix());

                    if (item.materialKey != lastMaterialKey)
                    {
                        if (custom)
                        {
                            shader->setVec2("UVScale", command.material->GetUVScale());
                            shader->setVec2("UVOffset", command.material->GetUVOffset());
                            BindCustomShaderUniforms(*shader, command.material->GetInstance(), *custom);
                        }
                        else
                        {
                            BindMaterialGBuffer(*shader, command.material);
                        }
                        lastMaterialKey = item.materialKey;
                    }
                }

                if (item.meshKey != lastMeshKey)
                {
                    command.mesh->Bind();
                    lastMeshKey = item.meshKey;
                }

                if constexpr (kSkeletal)
                    glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);
                else
                    glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT,
                        (const void*)(uintptr_t)(command.indexOffset * sizeof(unsigned int)));
            }

            FlushSlots();
        };

    if (!staticCommands.empty())
        RenderGBufferList(staticCommands, ShaderManager::Get("Geometry"), std::false_type{});

    if (!skeletalCommands.empty())
        RenderGBufferList(skeletalCommands, ShaderManager::Get("Geometry_Skeletal"), std::true_type{});

    if (!frame.terrainCommands.empty() && ctx.camera)
    {
        Shader& terrainShader = ShaderManager::Get("TerrainGeometry");
        terrainShader.use();
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        cullState = 1;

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
                command.transform->GetWorldMatrix(),
                ctx.camera->Position,
                &ctx.camera->frustum,
                command.terrain->lodDistanceMultiplier,
                command.terrain->maxLODLevels,
                instances
            );
            if (instances.empty())
                continue;

            command.lastDrawnPatchCount = static_cast<uint32_t>(instances.size());
            terrainShader.setUInt("u_EntityID", static_cast<uint32_t>(command.entityID));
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

        for (const auto& command : frame.terrainCommands)
        {
            if (!command.asset || !command.terrain || !command.transform)
                continue;
            TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
            if (!gpu)
                continue;

            TerrainCache::Get().RenderTreesGeometry(*gpu, *command.asset, *command.transform, *command.terrain, *ctx.camera, command.entityID, needsGBuffer);
            TerrainCache::Get().RenderGrassGeometry(*gpu, *command.asset, *command.terrain, command.entityID, needsGBuffer);
        }
        cullState = -1;
    }

    if (isEditMode && (!transparentCommands.empty() || !skeletalTransparentCommands.empty()))
    {
        GLenum pickBuffer = GL_COLOR_ATTACHMENT3;
        glDrawBuffers(1, &pickBuffer);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);

        auto RenderPickingList = [&](auto& commands, Shader& defaultShader, auto skeletalTag)
            {
                constexpr bool kSkeletal = decltype(skeletalTag)::value;

                Shader* boundShader = nullptr;
                uintptr_t lastMaterialKey = 0;
                uintptr_t lastMeshKey = 0;
                GLint boneLoc = -1;

                for (const auto& command : commands)
                {
                    if (!command.mesh || command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
                    if constexpr (kSkeletal)
                    {
                        if (command.mesh->worldAABB.IsValid() && !ctx.camera->Intersects(command.mesh->worldAABB)) continue;
                    }
                    else
                    {
                        if (!ctx.camera->Intersects(command.mesh->worldAABB)) continue;
                    }

                    auto& material = command.material;
                    auto customShaderAsset = material->GetInstance().GetCustomShaderAsset();
                    Shader* customShader = nullptr;
                    if (customShaderAsset && customShaderAsset->IsValid())
                        customShader = kSkeletal ? customShaderAsset->skeletalEntityBufferShader.get()
                        : customShaderAsset->entityBufferShader.get();
                    const bool hasCustom = customShader != nullptr;

                    Shader* targetShader = hasCustom ? customShader : &defaultShader;
                    if (targetShader != boundShader)
                    {
                        targetShader->use();
                        boundShader = targetShader;
                        lastMaterialKey = 0;
                        if (hasCustom) targetShader->setFloat("u_Time", currentTime);
                        if constexpr (kSkeletal)
                            boneLoc = glGetUniformLocation(targetShader->ID, "u_BoneMatrices");
                    }

                    if (hasCustom && customShaderAsset->renderModes.hasCullMode)
                        SetCull(customShaderAsset->renderModes.cullMode);
                    else
                        SetCull(material->GetCullMode());

                    targetShader->setMat4("model", command.transform->GetWorldMatrix());
                    targetShader->setUInt("u_EntityID", static_cast<uint32_t>(command.entityID));

                    if constexpr (kSkeletal)
                    {
                        if (boneLoc != -1 && command.skeleton && !command.skeleton->skinningPalette.empty())
                        {
                            GLsizei uploadCount = static_cast<GLsizei>(std::min(command.skeleton->skinningPalette.size(), MAX_BONES));
                            glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE,
                                glm::value_ptr(command.skeleton->skinningPalette[0]));
                        }
                    }

                    const uintptr_t matKey = PtrKey(material);
                    if (matKey != lastMaterialKey)
                    {
                        if (hasCustom)
                        {
                            targetShader->setVec2("UVScale", material->GetUVScale());
                            targetShader->setVec2("UVOffset", material->GetUVOffset());
                            BindCustomShaderUniforms(*targetShader, material->GetInstance(), *customShaderAsset);
                        }
                        else
                        {
                            if constexpr (!kSkeletal)
                                targetShader->setInt("billboardMode", static_cast<int>(material->GetBillboardMode()));
                            BindMaterialPicking(*targetShader, material);
                        }
                        lastMaterialKey = matKey;
                    }

                    const uintptr_t meshKey = PtrKey(command.mesh);
                    if (meshKey != lastMeshKey)
                    {
                        command.mesh->Bind();
                        lastMeshKey = meshKey;
                    }

                    if constexpr (kSkeletal)
                        glDrawElements(GL_TRIANGLES, command.mesh->indexCount, GL_UNSIGNED_INT, 0);
                    else
                        glDrawElements(GL_TRIANGLES, command.indexCount, GL_UNSIGNED_INT,
                            (const void*)(uintptr_t)(command.indexOffset * sizeof(unsigned int)));
                }

                FlushSlots();
            };

        if (!transparentCommands.empty())
            RenderPickingList(transparentCommands, ShaderManager::Get("EntityBuffer"), std::false_type{});

        if (!skeletalTransparentCommands.empty())
            RenderPickingList(skeletalTransparentCommands, ShaderManager::Get("EntityBuffer_Skeletal"), std::true_type{});

        glDepthMask(GL_TRUE);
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
    {
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}