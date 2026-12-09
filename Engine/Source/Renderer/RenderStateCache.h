#pragma once
#include "GLAD/gl.h"
#include "Core/GraphicsTypes.h"
#include <array>
#include <cstdint>

namespace rv {

class RenderStateCache
{
public:
    static constexpr uint32_t MaxTextureUnits = 32;

    void Reset()
    {
        m_BoundProgram = 0xFFFFFFFFu;
        m_BoundVAO = 0xFFFFFFFFu;
        m_BoundFBO = 0xFFFFFFFFu;
        m_BoundTextures.fill(0xFFFFFFFFu);
        m_BoundSamplers.fill(0xFFFFFFFFu);
        m_CullValid = false;
        m_DepthTestValid = false;
        m_DepthWriteValid = false;
        m_BlendValid = false;
        m_WireframeValid = false;
    }

    void UseProgram(GLuint program)
    {
        if (m_BoundProgram != program)
        {
            glUseProgram(program);
            m_BoundProgram = program;
        }
    }

    void BindVAO(GLuint vao)
    {
        if (m_BoundVAO != vao)
        {
            glBindVertexArray(vao);
            m_BoundVAO = vao;
        }
    }

    void BindFramebuffer(GLuint fbo)
    {
        if (m_BoundFBO != fbo)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            m_BoundFBO = fbo;
        }
    }

    void BindTexture2D(uint32_t unit, GLuint textureID)
    {
        if (unit >= MaxTextureUnits)
            return;
        if (m_BoundTextures[unit] != textureID)
        {
            glBindTextureUnit(unit, textureID);
            m_BoundTextures[unit] = textureID;
        }
    }

    void BindSampler(uint32_t unit, GLuint samplerID)
    {
        if (unit >= MaxTextureUnits)
            return;
        if (m_BoundSamplers[unit] != samplerID)
        {
            glBindSampler(unit, samplerID);
            m_BoundSamplers[unit] = samplerID;
        }
    }

    void SetCullMode(CullMode mode)
    {
        if (m_CullValid && m_CullMode == mode)
            return;
        m_CullValid = true;
        m_CullMode = mode;

        switch (mode)
        {
        case CullMode::Back:
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
            break;
        case CullMode::Front:
            glEnable(GL_CULL_FACE);
            glCullFace(GL_FRONT);
            break;
        case CullMode::Disabled:
            glDisable(GL_CULL_FACE);
            break;
        }
    }

    void SetDepthTest(bool enabled)
    {
        if (m_DepthTestValid && m_DepthTest == enabled)
            return;
        m_DepthTestValid = true;
        m_DepthTest = enabled;

        if (enabled) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
    }

    void SetDepthWrite(bool enabled)
    {
        if (m_DepthWriteValid && m_DepthWrite == enabled)
            return;
        m_DepthWriteValid = true;
        m_DepthWrite = enabled;

        glDepthMask(enabled ? GL_TRUE : GL_FALSE);
    }

    void SetBlend(bool enabled, BlendMode mode = BlendMode::Mix)
    {
        if (m_BlendValid && m_BlendEnabled == enabled && (!enabled || m_BlendMode == mode))
            return;
        m_BlendValid = true;
        m_BlendEnabled = enabled;
        m_BlendMode = mode;

        if (!enabled)
        {
            glDisable(GL_BLEND);
            return;
        }

        glEnable(GL_BLEND);
        switch (mode)
        {
        case BlendMode::Mix:
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case BlendMode::Add:
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            break;
        case BlendMode::Subtract:
            glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            break;
        case BlendMode::Multiply:
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_DST_COLOR, GL_ZERO);
            break;
        }
    }

    void SetWireframe(bool wireframe)
    {
        if (m_WireframeValid && m_Wireframe == wireframe)
            return;
        m_WireframeValid = true;
        m_Wireframe = wireframe;
        glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
    }

private:
    GLuint m_BoundProgram = 0xFFFFFFFFu;
    GLuint m_BoundVAO = 0xFFFFFFFFu;
    GLuint m_BoundFBO = 0xFFFFFFFFu;
    std::array<GLuint, MaxTextureUnits> m_BoundTextures{};
    std::array<GLuint, MaxTextureUnits> m_BoundSamplers{};

    bool m_CullValid = false;
    CullMode m_CullMode = CullMode::Back;
    bool m_DepthTestValid = false;
    bool m_DepthTest = true;
    bool m_DepthWriteValid = false;
    bool m_DepthWrite = true;
    bool m_BlendValid = false;
    bool m_BlendEnabled = false;
    BlendMode m_BlendMode = BlendMode::Mix;
    bool m_WireframeValid = false;
    bool m_Wireframe = false;
};

}
