#include "rvelapch.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUMaterial.h"
#include "Asset/Types/MaterialData.h"
#include "MaterialOutlinePass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/Renderer.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>

using namespace rv;

void MaterialOutlinePass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    FramebufferDesc desc;
    desc.width = ctx.viewportWidth;
    desc.height = ctx.viewportHeight;
    desc.colorAttachments = {
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Nearest, FramebufferWrapMode::ClampToEdge },
        { FramebufferTextureFormat::RGBA16F, FramebufferFilterMode::Nearest, FramebufferWrapMode::ClampToEdge }
    };
    desc.hasDepth = true;
    desc.depthAttachment = { FramebufferTextureFormat::Depth32F };

    m_MaskFramebuffer = Framebuffer(desc);

    frame.registry.Register(RenderTargetID::MaterialMaskColor, { RenderResourceType::Texture, m_MaskFramebuffer.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::MaterialMaskInfo,  { RenderResourceType::Texture, m_MaskFramebuffer.GetColorAttachment(1) });
    frame.registry.Register(RenderTargetID::MaterialMaskFBO,   { RenderResourceType::Framebuffer, m_MaskFramebuffer.GetID() });
}

void MaterialOutlinePass::OnResize(uint32_t width, uint32_t height, RenderFrame& frame)
{
    if (m_MaskFramebuffer.GetWidth() == width && m_MaskFramebuffer.GetHeight() == height)
        return;

    m_MaskFramebuffer.Resize(width, height);

    frame.registry.Register(RenderTargetID::MaterialMaskColor, { RenderResourceType::Texture, m_MaskFramebuffer.GetColorAttachment(0) });
    frame.registry.Register(RenderTargetID::MaterialMaskInfo,  { RenderResourceType::Texture, m_MaskFramebuffer.GetColorAttachment(1) });
    frame.registry.Register(RenderTargetID::MaterialMaskFBO,   { RenderResourceType::Framebuffer, m_MaskFramebuffer.GetID() });
}

void MaterialOutlinePass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    bool hasAnyOutline = false;
    bool hasNonXRay = false;
    float maxOutlineWidth = 1.0f;
    bool hasDynamicScale = false;

    auto CheckCommands = [&](const auto& commands) {
        for (const auto& cmd : commands)
        {
            if (cmd.material && cmd.material->data.hasOutline)
            {
                hasAnyOutline = true;
                if (!cmd.material->data.outlineXRay)
                    hasNonXRay = true;
                maxOutlineWidth = std::max(maxOutlineWidth, cmd.material->data.outlineWidth);
                if (!cmd.material->data.outlineFixedSize)
                    hasDynamicScale = true;
            }
        }
    };

    CheckCommands(frame.opaqueCommands);
    CheckCommands(frame.transparentCommands);
    CheckCommands(frame.skeletalOpaqueCommands);
    CheckCommands(frame.skeletalTransparentCommands);

    if (!hasAnyOutline)
        return;

    int outlineRadius = static_cast<int>(std::ceil(maxOutlineWidth));
    if (hasDynamicScale)
        outlineRadius = std::max(outlineRadius, 4);
    outlineRadius = std::clamp(outlineRadius, 1, 8);

    if (m_MaskFramebuffer.GetWidth() != ctx.viewportWidth || m_MaskFramebuffer.GetHeight() != ctx.viewportHeight)
        OnResize(ctx.viewportWidth, ctx.viewportHeight, frame);

    m_MaskFramebuffer.BindViewport();

    GLfloat zeroColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    glClearBufferfv(GL_COLOR, 0, zeroColor);
    glClearBufferfv(GL_COLOR, 1, zeroColor);
    glClear(GL_DEPTH_BUFFER_BIT);

    if (hasNonXRay)
    {
        GLuint gbufferID = frame.registry.GetID(RenderTargetID::GBuffer);
        if (gbufferID != 0)
        {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, gbufferID);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_MaskFramebuffer.GetID());
            glBlitFramebuffer(0, 0, ctx.viewportWidth, ctx.viewportHeight, 0, 0, ctx.viewportWidth, ctx.viewportHeight, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
            m_MaskFramebuffer.BindViewport();
        }
    }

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

    {
        Shader& shader = ShaderManager::Get("MaterialMask");
        shader.use();

        auto RenderList = [&](const auto& commands) {
            for (const auto& cmd : commands)
            {
                if (!cmd.mesh || cmd.indexCount == 0 || !cmd.material || !cmd.material->data.hasOutline) continue;
                const auto& mat = *cmd.material;
                const auto& d = mat.data;

                state.SetDepthTest(!d.outlineXRay);
                if (!d.outlineXRay) glDepthFunc(GL_LEQUAL);
                state.SetDepthWrite(false);
                state.SetCullMode(d.cullMode);

                shader.setMat4("model", cmd.worldMatrix);
                shader.setInt("billboardMode", static_cast<int>(d.billboardMode));
                shader.setVec4("u_OutlineColor", d.outlineColor);
                shader.setFloat("u_OutlineWidth", d.outlineWidth);
                shader.setBool("u_OutlineFixedSize", d.outlineFixedSize);
                shader.setBool("u_OutlineXRay", d.outlineXRay);

                BindMaterial(shader, mat);
                cmd.mesh->Bind();
                glDrawElements(GL_TRIANGLES, cmd.indexCount, GL_UNSIGNED_INT,
                    reinterpret_cast<const void*>(static_cast<uintptr_t>(cmd.indexOffset * sizeof(unsigned int))));
            }
        };

        RenderList(frame.opaqueCommands);
        RenderList(frame.transparentCommands);
    }

    if (!frame.skeletalOpaqueCommands.empty() || !frame.skeletalTransparentCommands.empty())
    {
        Shader& skeletalShader = ShaderManager::Get("MaterialMask_Skeletal");
        skeletalShader.use();
        GLint boneLoc = glGetUniformLocation(skeletalShader.ID, "u_BoneMatrices");

        auto RenderSkeletalList = [&](const auto& commands) {
            for (const auto& cmd : commands)
            {
                if (!cmd.mesh || cmd.mesh->indexCount == 0 || !cmd.material || !cmd.material->data.hasOutline) continue;
                const auto& mat = *cmd.material;
                const auto& d = mat.data;

                state.SetDepthTest(!d.outlineXRay);
                if (!d.outlineXRay) glDepthFunc(GL_LEQUAL);
                state.SetDepthWrite(false);
                state.SetCullMode(d.cullMode);

                skeletalShader.setMat4("model", cmd.worldMatrix);
                skeletalShader.setVec4("u_OutlineColor", d.outlineColor);
                skeletalShader.setFloat("u_OutlineWidth", d.outlineWidth);
                skeletalShader.setBool("u_OutlineFixedSize", d.outlineFixedSize);
                skeletalShader.setBool("u_OutlineXRay", d.outlineXRay);

                if (boneLoc != -1 && cmd.boneMatrices && cmd.boneCount > 0)
                    glUniformMatrix4fv(boneLoc, static_cast<GLsizei>(cmd.boneCount), GL_FALSE, glm::value_ptr(cmd.boneMatrices[0]));

                BindMaterial(skeletalShader, mat);
                cmd.mesh->Bind();
                glDrawElements(GL_TRIANGLES, cmd.mesh->indexCount, GL_UNSIGNED_INT, 0);
            }
        };

        RenderSkeletalList(frame.skeletalOpaqueCommands);
        RenderSkeletalList(frame.skeletalTransparentCommands);
    }

    state.BindSampler(0, 0);
    state.SetCullMode(CullMode::Back);
    state.SetDepthTest(true);
    state.SetDepthWrite(true);

    GLuint finalFboID = frame.registry.GetID(RenderTargetID::ScreenBuffer);
    if (finalFboID == 0)
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboID);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    state.SetDepthTest(false);
    state.SetDepthWrite(false);
    state.SetBlend(true, BlendMode::Mix);

    Shader& outlineShader = ShaderManager::Get("MaterialOutline");
    outlineShader.use();
    outlineShader.setInt("u_Radius", outlineRadius);
    glBindTextureUnit(0, m_MaskFramebuffer.GetColorAttachment(0));
    glBindTextureUnit(1, m_MaskFramebuffer.GetColorAttachment(1));

    GLuint depthID = frame.registry.GetID(RenderTargetID::DepthTexture);
    if (depthID != 0)
        glBindTextureUnit(2, depthID);

    Renderer::DrawFullScreenQuad();

    glBindTextureUnit(0, 0);
    glBindTextureUnit(1, 0);
    glBindTextureUnit(2, 0);

    state.SetBlend(false);
    state.SetDepthTest(true);
    state.SetDepthWrite(true);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
