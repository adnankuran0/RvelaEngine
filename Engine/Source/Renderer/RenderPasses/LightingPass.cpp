#include "rvelapch.h"
#include "LightingPass.h"
#include "Core/Log.h"
#include "Asset/AssetUUID.h"
#include "Asset/AssetManager.h"
#include "Scene/Components.h"
#include "Renderer/RenderContext.h"
#include "Scene/Scene.h"
#include "Scene/Environment.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/TextureCache.h"
#include "Renderer/TerrainCache.h"
#include "Renderer/ReflectionProbeManager.h"
#include "Utils/ProjectManager.h"
#include "Core/Time.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <type_traits>
#include <vector>
#include <tuple>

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

    struct OpaqueGLState
    {
        int  cull = -1; // -1 unknown, 0 disabled, 1 back, 2 front
        bool depthTest = true;
        bool depthMask = true;
        bool blend = false;
        int  blendMode = -1;
        bool wire = false;
    };
}

void LightingPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    // MSAA framebuffer
    FramebufferDesc screenDesc;
    screenDesc.width = ctx.viewportWidth;
    screenDesc.height = ctx.viewportHeight;
    screenDesc.samples = 1;
    if (ProjectManager::IsProjectLoaded())
    {
        screenDesc.samples = ProjectManager::GetActiveProject()->GetSettings().msaaSamples;
    }
    screenDesc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F }
    };
    screenDesc.hasDepth = true;
    screenDesc.depthAttachment = { FramebufferTextureFormat::Depth32F };

    m_ScreenFramebuffer = Framebuffer(screenDesc);

    // Intermediate framebuffer
    FramebufferDesc intermediateDesc;
    intermediateDesc.width = ctx.viewportWidth;
    intermediateDesc.height = ctx.viewportHeight;
    intermediateDesc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Linear }
    };
    intermediateDesc.hasDepth = false;

    m_IntermediateFramebuffer = Framebuffer(intermediateDesc);

    frame.registry.Register("ScreenTexture", { RenderResourceType::Texture, m_IntermediateFramebuffer.GetColorAttachment(0) });
    frame.registry.Register("ScreenBuffer", { RenderResourceType::Framebuffer, m_ScreenFramebuffer.GetID() });
    frame.registry.Register("IntermediateBuffer", { RenderResourceType::Framebuffer, m_IntermediateFramebuffer.GetID() });
}

void LightingPass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_ScreenFramebuffer.GetWidth() == width && m_ScreenFramebuffer.GetHeight() == height)
        return;

    m_ScreenFramebuffer.Resize(width, height);
    m_IntermediateFramebuffer.Resize(width, height);

    frame.registry.Register("ScreenTexture", { RenderResourceType::Texture, m_IntermediateFramebuffer.GetColorAttachment(0) });
    frame.registry.Register("ScreenBuffer", { RenderResourceType::Framebuffer, m_ScreenFramebuffer.GetID() });
    frame.registry.Register("IntermediateBuffer", { RenderResourceType::Framebuffer, m_IntermediateFramebuffer.GetID() });
}

void LightingPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    auto& staticCommands = frame.opaqueCommands;
    auto& skeletalCommands = frame.skeletalOpaqueCommands;
    auto& resourceRegistry = frame.registry;

    const float currentTime = static_cast<float>(Time::GetCurrentTime());

    auto i_DirectionalShadowMap = resourceRegistry.Get("DirectionalShadowMap")->id;
    auto i_PointShadowMap = resourceRegistry.Get("PointShadowMap")->id;
    auto* spotRes = resourceRegistry.Get("SpotShadowMap");
    GLuint i_SpotShadowMap = spotRes ? spotRes->id : 0;
    auto i_SSAO = resourceRegistry.Get("SSAOTexture")->id;
    auto* contactShadowRes = resourceRegistry.Get("ContactShadowTexture");
    GLuint i_ContactShadow = contactShadowRes ? contactShadowRes->id : 0;
    uint32_t targetSamples = 1;
    if (ProjectManager::IsProjectLoaded())
    {
        targetSamples = ProjectManager::GetActiveProject()->GetSettings().msaaSamples;
    }

    if (m_ScreenFramebuffer.GetSamples() != targetSamples)
    {
        m_ScreenFramebuffer.SetSamples(targetSamples);
        resourceRegistry.Register("ScreenBuffer", { RenderResourceType::Framebuffer, m_ScreenFramebuffer.GetID() });
    }

    auto* gbufferRes = resourceRegistry.Get("GBuffer");
    bool useDepthPrepass = (targetSamples == 1) && !ctx.wireframe && (gbufferRes && gbufferRes->id != 0);

    if (useDepthPrepass)
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, gbufferRes->id);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_ScreenFramebuffer.GetID());
        glBlitFramebuffer(
            0, 0, ctx.viewportWidth, ctx.viewportHeight,
            0, 0, ctx.viewportWidth, ctx.viewportHeight,
            GL_DEPTH_BUFFER_BIT, GL_NEAREST
        );

        m_ScreenFramebuffer.BindViewport();

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    else
    {
        m_ScreenFramebuffer.BindViewport();

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }

    constexpr int DIR_SHADOW_MAP_SLOT = 6;
    constexpr int POINT_SHADOW_MAP_SLOT = 7;
    constexpr int SSAO_SLOT = 11;
    constexpr int ARM_MAP_SLOT = 12;
    constexpr int SPOT_SHADOW_MAP_SLOT = 13;
    constexpr int CONTACT_SHADOW_SLOT = 17;

    auto& env = *ctx.environment;
    auto& skybox = env.GetSkybox();

    auto BindGlobalTextures = [&]() {
        glBindTextureUnit(DIR_SHADOW_MAP_SLOT, i_DirectionalShadowMap);
        glBindTextureUnit(POINT_SHADOW_MAP_SLOT, i_PointShadowMap);
        glBindTextureUnit(SPOT_SHADOW_MAP_SLOT, i_SpotShadowMap);
        glBindTextureUnit(8, skybox.GetIrradianceMap());
        glBindTextureUnit(9, skybox.GetPrefilterMap());
        glBindTextureUnit(10, skybox.GetBRDFLUTTexture());
        glBindTextureUnit(SSAO_SLOT, i_SSAO);
        glBindTextureUnit(CONTACT_SHADOW_SLOT, i_ContactShadow);

        constexpr int REFLECTION_PROBE_SLOT = 28;
        glBindTextureUnit(REFLECTION_PROBE_SLOT, ReflectionProbeManager::Get().GetCubeArrayTexture());

        auto* screenRes = resourceRegistry.Get("ScreenTexture");
        if (screenRes && screenRes->id != 0)
            glBindTextureUnit(14, screenRes->id);

        auto* depthRes = resourceRegistry.Get("DepthTexture");
        if (depthRes && depthRes->id != 0)
            glBindTextureUnit(15, depthRes->id);

        auto* normalRes = resourceRegistry.Get("NormalTexture");
        if (normalRes && normalRes->id != 0)
            glBindTextureUnit(16, normalRes->id);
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

        constexpr int REFLECTION_PROBE_SLOT = 28;
        shader.setInt("reflectionProbeArray", REFLECTION_PROBE_SLOT);

        auto* screenRes = resourceRegistry.Get("ScreenTexture");
        if (screenRes && screenRes->id != 0)
            shader.setInt("u_EngineScreenTexture", 14);

        auto* depthRes = resourceRegistry.Get("DepthTexture");
        if (depthRes && depthRes->id != 0)
            shader.setInt("u_EngineDepthTexture", 15);

        auto* normalRes = resourceRegistry.Get("NormalTexture");
        if (normalRes && normalRes->id != 0)
            shader.setInt("u_EngineNormalTexture", 16);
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
        };

    auto ApplyGlobalUniformsOnce = [&](Shader& shader, bool isDefaultShader) {
        if (std::find(globalsApplied.begin(), globalsApplied.end(), &shader) != globalsApplied.end())
            return;
        ApplyGlobalUniforms(shader);
        if (isDefaultShader)
            InitMaterialSamplerUniforms(shader);
        globalsApplied.push_back(&shader);
        };

    OpaqueGLState gl;
    gl.depthMask = !useDepthPrepass;
    gl.wire = false;

    auto SetCull = [&](CullMode mode) {
        int v = (mode == CullMode::Disabled) ? 0 : (mode == CullMode::Back ? 1 : 2);
        if (v == gl.cull) return;
        if (v == 0) {
            glDisable(GL_CULL_FACE);
        }
        else {
            if (gl.cull <= 0) glEnable(GL_CULL_FACE);
            glCullFace(v == 1 ? GL_BACK : GL_FRONT);
        }
        gl.cull = v;
        };

    auto ApplyBlendMode = [](BlendMode mode) {
        switch (mode) {
        case BlendMode::Mix:
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glBlendEquation(GL_FUNC_ADD);
            break;
        case BlendMode::Add:
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glBlendEquation(GL_FUNC_ADD);
            break;
        case BlendMode::Subtract:
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
            break;
        case BlendMode::Multiply:
            glBlendFunc(GL_DST_COLOR, GL_ZERO);
            glBlendEquation(GL_FUNC_ADD);
            break;
        }
        };

    auto SetRenderModes = [&](const ShaderAsset* custom) {
        const bool wantBlend = custom && custom->renderModes.hasBlendMode;
        if (wantBlend)
        {
            if (!gl.blend) { glEnable(GL_BLEND); gl.blend = true; }
            int bm = static_cast<int>(custom->renderModes.blendMode);
            if (bm != gl.blendMode) { ApplyBlendMode(custom->renderModes.blendMode); gl.blendMode = bm; }
        }
        else if (gl.blend)
        {
            glDisable(GL_BLEND);
            gl.blend = false;
        }

        const bool wantDepthTest = !(custom && custom->renderModes.depthTestDisabled);
        if (wantDepthTest != gl.depthTest)
        {
            if (wantDepthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
            gl.depthTest = wantDepthTest;
        }

        const bool wantDepthMask = (custom && custom->renderModes.depthDrawDisabled) ? false : !useDepthPrepass;
        if (wantDepthMask != gl.depthMask)
        {
            glDepthMask(wantDepthMask ? GL_TRUE : GL_FALSE);
            gl.depthMask = wantDepthMask;
        }

        const bool wantWire = ctx.wireframe || (custom && custom->renderModes.wireframe);
        if (wantWire != gl.wire)
        {
            glPolygonMode(GL_FRONT_AND_BACK, wantWire ? GL_LINE : GL_FILL);
            gl.wire = wantWire;
        }
        };

    uint32_t activeMapMask = 0;

    auto BindMap = [&](Shader& shader, MaterialComponent* material, const char* useName, int slot, bool isUsing, const auto& tex)
        {
            shader.setBool(useName, isUsing);
            const uint32_t bit = 1u << slot;
            if (isUsing && tex)
            {
                TextureCache::Get().GetOrCreate(tex).Bind(slot);
                material->GetSampler().Bind(slot);
                activeMapMask |= bit;
            }
            else if (activeMapMask & bit)
            {
                glBindSampler(slot, 0);
                glBindTextureUnit(slot, 0);
                activeMapMask &= ~bit;
            }
        };

    auto SetupMaterial = [&](Shader& shader, MaterialComponent* material) {
        shader.setInt("shadingMode", static_cast<int>(material->GetShadingMode()));
        shader.setInt("billboardMode", static_cast<int>(material->GetBillboardMode()));
        shader.setBool("receiveShadows", material->GetReceiveShadows());
        shader.setInt("transparencyMode", static_cast<int>(material->GetTransparencyMode()));
        shader.setFloat("alphaCutoff", material->GetAlphaCutoff());
        shader.setVec2("UVScale", material->GetUVScale());
        shader.setVec2("UVOffset", material->GetUVOffset());
        shader.setBool("useTriplanar", material->GetUseTriplanar());
        shader.setBool("useWorldTriplanar", material->GetUseWorldTriplanar());
        shader.setFloat("triplanarSharpness", material->GetTriplanarSharpness());
        shader.setVec4("albedoColor", material->GetAlbedoColor());
        shader.setVec3("emmisiveColor", material->GetEmissiveColor());
        shader.setFloat("emmisiveIntensity", material->GetEmissiveIntensity());
        shader.setFloat("metallicValue", material->GetMetallic());
        shader.setFloat("roughnessValue", material->GetRoughness());
        shader.setFloat("aoValue", material->GetAO());
        shader.setFloat("normalScale", material->GetNormalScale());
        shader.setFloat("specularIntensity", material->GetSpecular());
        shader.setFloat("heightScale", material->GetHeightScale());
        shader.setBool("invertHeight", material->GetInvertHeight());

        BindMap(shader, material, "useAlbedoMap", 0, material->IsUsingAlbedoMap(), material->GetAlbedoTexture());
        BindMap(shader, material, "useNormalMap", 1, material->IsUsingNormalMap(), material->GetNormalTexture());
        BindMap(shader, material, "useMetallicMap", 2, material->IsUsingMetallicMap(), material->GetMetallicTexture());
        BindMap(shader, material, "useRoughnessMap", 3, material->IsUsingRoughnessMap(), material->GetRoughnessTexture());
        BindMap(shader, material, "useAOMap", 4, material->IsUsingAOMap(), material->GetAOTexture());
        BindMap(shader, material, "useHeightMap", 5, material->IsUsingHeightMap(), material->GetHeightTexture());
        BindMap(shader, material, "useARMMap", ARM_MAP_SLOT, material->IsUsingARMMap(), material->GetARMTexture());
        };

    auto CleanupMaterialSamplers = [&]() {
        for (int slot = 0; slot < 6; ++slot)
            glBindSampler(slot, 0);
        glBindSampler(ARM_MAP_SLOT, 0);
        for (int slot = 18; slot < 28; ++slot)
        {
            glBindSampler(slot, 0);
            glBindTextureUnit(slot, 0);
        }
        activeMapMask = 0;
        };

    auto BindCustomShaderUniforms = [](Shader& shader, const MaterialInstance& inst, const ShaderAsset& shaderAsset) {
        int nextTextureSlot = 18;
        const auto& overrides = inst.GetCustomUniformOverrides();
        const auto& cached = inst.GetCachedCustomUniforms();

        for (const auto& uDef : shaderAsset.uniforms)
        {
            if (uDef.engineTexture != EngineTextureType::None)
            {
                if (uDef.hasCustomSampler)
                {
                    auto itSampler = shaderAsset.samplers.find(uDef.name);
                    if (itSampler != shaderAsset.samplers.end() && itSampler->second)
                    {
                        if (uDef.engineTexture == EngineTextureType::Screen)
                            itSampler->second->Bind(14);
                        else if (uDef.engineTexture == EngineTextureType::Depth)
                            itSampler->second->Bind(15);
                        else if (uDef.engineTexture == EngineTextureType::Normal)
                            itSampler->second->Bind(16);
                    }
                }
                continue;
            }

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
                    else
                    {
                        inst.GetSampler().Bind(nextTextureSlot);
                    }
                }
                else
                {
                    inst.GetSampler().Bind(nextTextureSlot);
                }
                nextTextureSlot++;
                break;
            }
        }
        };

    static std::vector<DrawItem> s_DrawItems;

    auto PtrKey = [](const auto& p) -> uintptr_t {
        return p ? reinterpret_cast<uintptr_t>(&*p) : uintptr_t(0);
        };

    auto RenderOpaqueList = [&](auto& commands, Shader& defaultShader, auto skeletalTag)
        {
            constexpr bool kSkeletal = decltype(skeletalTag)::value;

            s_DrawItems.clear();
            s_DrawItems.reserve(commands.size());

            for (uint32_t i = 0; i < static_cast<uint32_t>(commands.size()); ++i)
            {
                auto& command = commands[i];
                if (!command.mesh) continue;

                if constexpr (kSkeletal)
                {
                    if (command.mesh->indexCount == 0 || !command.mesh->gpuMesh) continue;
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
                    Shader* cs = kSkeletal ? asset->skeletalShader.get() : asset->staticShader.get();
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

            for (size_t n = 0; n < s_DrawItems.size(); ++n)
            {
                const DrawItem& item = s_DrawItems[n];
                auto& command = commands[item.index];
                ShaderAsset* custom = item.custom;
                Shader* shader = item.shader ? item.shader : &defaultShader;

                if (shader != boundShader)
                {
                    shader->use();
                    ApplyGlobalUniformsOnce(*shader, custom == nullptr);
                    shader->setFloat("u_Time", currentTime);
                    if constexpr (kSkeletal)
                        boneLoc = glGetUniformLocation(shader->ID, "u_BoneMatrices");
                    boundShader = shader;
                    lastMaterialKey = 0;
                    lastSkeletonKey = 0;
                }

                SetRenderModes(custom);
                SetCull((custom && custom->renderModes.hasCullMode) ? custom->renderModes.cullMode
                    : command.material->GetCullMode());

                if (item.materialKey != lastMaterialKey)
                {
                    if (custom)
                    {
                        if (custom->isLit)
                            shader->setBool("receiveShadows", command.material->GetReceiveShadows());
                        BindCustomShaderUniforms(*shader, command.material->GetInstance(), *custom);
                        shader->setVec2("UVScale", command.material->GetUVScale());
                        shader->setVec2("UVOffset", command.material->GetUVOffset());
                    }
                    else
                    {
                        SetupMaterial(*shader, command.material);
                    }
                    lastMaterialKey = item.materialKey;
                }

                // Perobject state
                shader->setMat4("model", command.transform->GetWorldMatrix());
                shader->setMat3("normalMatrix", command.transform->GetNormalMatrix());

                if constexpr (kSkeletal)
                {
                    if (boneLoc != -1 && command.skeleton && !command.skeleton->skinningPalette.empty()
                        && (item.skeletonKey != lastSkeletonKey))
                    {
                        GLsizei uploadCount = static_cast<GLsizei>(std::min(command.skeleton->skinningPalette.size(), MAX_BONES));
                        glUniformMatrix4fv(boneLoc, uploadCount, GL_FALSE,
                            glm::value_ptr(command.skeleton->skinningPalette[0]));
                        lastSkeletonKey = item.skeletonKey;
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

                if (custom)
                {
                    const ShaderAsset* nextCustom = (n + 1 < s_DrawItems.size()) ? s_DrawItems[n + 1].custom : nullptr;
                    if (nextCustom != custom)
                    {
                        CleanupMaterialSamplers();
                        lastMaterialKey = 0;
                    }
                }
            }

            // back to default state
            SetRenderModes(nullptr);
        };

    if (!staticCommands.empty() || !skeletalCommands.empty())
    {
        glDisable(GL_STENCIL_TEST);
        if (ctx.wireframe)
        {
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            gl.wire = true;
        }
        BindGlobalTextures();

        if (!staticCommands.empty())
            RenderOpaqueList(staticCommands, ShaderManager::Get("PBR"), std::false_type{});

        if (!skeletalCommands.empty())
            RenderOpaqueList(skeletalCommands, ShaderManager::Get("PBR_Skeletal"), std::true_type{});
    }

    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);


    if (!frame.terrainCommands.empty() && ctx.camera)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(useDepthPrepass ? GL_LEQUAL : GL_LESS);
        glDepthMask(useDepthPrepass ? GL_FALSE : GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_STENCIL_TEST);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        if (ctx.wireframe)
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

        Shader& terrainShader = ShaderManager::Get("TerrainPBR");
        BindGlobalTexturesAndUniforms(terrainShader);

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
                command.transform->GetWorldMatrix(),
                ctx.camera->Position,
                &ctx.camera->frustum,
                command.terrain->lodDistanceMultiplier,
                command.terrain->maxLODLevels,
                instances
            );
            command.lastDrawnPatchCount = static_cast<uint32_t>(instances.size());
            if (instances.empty())
                continue;

            terrainShader.setBool("receiveShadows", command.terrain->receiveShadows);

            bool showBrush = isEditScene && brush.active && brush.targetEntity == command.entityID;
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
            Shader& treeShader = ShaderManager::Get("TreeInstancedPBR");
            BindGlobalTexturesAndUniforms(treeShader);
            for (const auto& command : frame.terrainCommands)
            {
                if (!command.asset || !command.terrain || !command.transform)
                    continue;
                if (!command.terrain->drawTrees || command.asset->GetTreeInstances().empty())
                    continue;
                TerrainGPUData* gpu = TerrainCache::Get().PrepareTerrain(command.asset);
                if (!gpu)
                    continue;
                TerrainCache::Get().RenderTreesPBR(treeShader, *gpu, *command.asset, *command.transform, *command.terrain, *ctx.camera);
            }
        }

        if (hasAnyGrass)
        {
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

        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LESS);
    }

    if (ctx.wireframe)
    {
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}