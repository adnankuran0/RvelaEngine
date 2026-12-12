#pragma once
#include "Renderer/Framebuffer.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/Renderer.h"
#include "Core/ProjectManager.h"

namespace rv {

class TemporalAccumulator
{
public:
    static bool IsEnabled()
    {
        if (!ProjectManager::IsProjectLoaded())
            return false;
        return ProjectManager::GetActiveProject()->GetSettings().temporalDenoising;
    }

    void Reset()
    {
        m_HistoryValid = false;
        m_FrameIndex = 0;
    }

    float GetNoiseOffset() const
    {
        if (!IsEnabled())
            return 0.0f;
        return std::fmod(static_cast<float>(m_FrameIndex) * 0.61803398875f, 1.0f);
    }

    void Resize(uint32_t width, uint32_t height)
    {
        if (m_Initialized && (m_Width != width || m_Height != height))
        {
            m_History[0].Resize(width, height);
            m_History[1].Resize(width, height);
            m_Width = width;
            m_Height = height;
        }
        m_HistoryValid = false;
    }

    GLuint Execute(
        GLuint currentTex,
        uint32_t width,
        uint32_t height,
        FramebufferTextureFormat format,
        const RenderFrame& frame,
        float blendFactor = 0.88f,
        float depthThreshold = 0.06f,
        float clampGamma = 1.5f)
    {
        if (!IsEnabled() || currentTex == 0 || width == 0 || height == 0)
        {
            m_HistoryValid = false;
            return currentTex;
        }

        GLuint velocityTex = frame.registry.GetID(RenderTargetID::VelocityTexture);
        GLuint currDepthTex = frame.registry.GetID(RenderTargetID::CurrLinearDepthTexture);
        GLuint prevDepthTex = frame.registry.GetID(RenderTargetID::PrevLinearDepthTexture);

        if (velocityTex == 0 || currDepthTex == 0)
        {
            m_HistoryValid = false;
            return currentTex;
        }

        if (!m_Initialized || m_Format != format)
        {
            FramebufferDesc desc;
            desc.width = width;
            desc.height = height;
            desc.hasDepth = false;
            desc.colorAttachments = {
                { format, FramebufferFilterMode::Linear, FramebufferWrapMode::ClampToEdge }
            };
            m_History[0] = Framebuffer(desc);
            m_History[1] = Framebuffer(desc);
            m_Width = width;
            m_Height = height;
            m_Format = format;
            m_Initialized = true;
            m_HistoryValid = false;
        }
        else if (m_Width != width || m_Height != height)
        {
            Resize(width, height);
        }

        int readIndex = 1 - m_WriteIndex;
        Framebuffer& writeFBO = m_History[m_WriteIndex];
        Framebuffer& readFBO = m_History[readIndex];

        bool historyValid = m_HistoryValid && (prevDepthTex != 0);

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);

        writeFBO.BindViewport();
        RefreshUniforms();
        m_Shader->use();

        if (m_TexelSize != -1)
            glUniform2f(m_TexelSize, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height));
        if (m_HistoryValidLoc != -1)
            glUniform1i(m_HistoryValidLoc, historyValid ? 1 : 0);
        if (m_BlendFactorLoc != -1)
            glUniform1f(m_BlendFactorLoc, blendFactor);
        if (m_DepthThresholdLoc != -1)
            glUniform1f(m_DepthThresholdLoc, depthThreshold);
        if (m_ClampGammaLoc != -1)
            glUniform1f(m_ClampGammaLoc, clampGamma);

        for (GLuint u = 0; u < 5; ++u)
            glBindSampler(u, 0);

        glBindTextureUnit(0, currentTex);
        glBindTextureUnit(1, readFBO.GetColorAttachment(0));
        glBindTextureUnit(2, velocityTex);
        glBindTextureUnit(3, currDepthTex);
        glBindTextureUnit(4, prevDepthTex != 0 ? prevDepthTex : currDepthTex);

        Renderer::DrawFullScreenQuad();

        GLuint resultTex = writeFBO.GetColorAttachment(0);
        m_HistoryValid = true;
        m_WriteIndex = readIndex;
        m_FrameIndex = (m_FrameIndex + 1) % 64;

        return resultTex;
    }

private:
    void RefreshUniforms()
    {
        if (!m_Shader)
            m_Shader = &ShaderManager::Get("TemporalAccumulate");
        if (m_ProgramID == m_Shader->ID)
            return;

        m_ProgramID = m_Shader->ID;
        m_TexelSize = m_Shader->GetUniformLocation("u_TexelSize");
        m_HistoryValidLoc = m_Shader->GetUniformLocation("u_HistoryValid");
        m_BlendFactorLoc = m_Shader->GetUniformLocation("u_BlendFactor");
        m_DepthThresholdLoc = m_Shader->GetUniformLocation("u_DepthThreshold");
        m_ClampGammaLoc = m_Shader->GetUniformLocation("u_ClampGamma");
    }

    Framebuffer m_History[2];
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    FramebufferTextureFormat m_Format = FramebufferTextureFormat::RGBA16F;
    bool m_Initialized = false;
    bool m_HistoryValid = false;
    int m_WriteIndex = 0;
    uint32_t m_FrameIndex = 0;

    Shader* m_Shader = nullptr;
    GLuint m_ProgramID = 0;
    GLint m_TexelSize = -1;
    GLint m_HistoryValidLoc = -1;
    GLint m_BlendFactorLoc = -1;
    GLint m_DepthThresholdLoc = -1;
    GLint m_ClampGammaLoc = -1;
};

}
