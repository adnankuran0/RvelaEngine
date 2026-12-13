#pragma once
#include "Renderer/RenderPass.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Framebuffer.h"
#include "Core/ProjectSettings.h"

namespace rv {

class Shader;

class CompositePass : public RenderPass
{
public:
	const char* GetName() const override { return "CompositePass"; }
    ~CompositePass() override;
    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
    struct AutoExposureUniforms
    {
        Shader* shader = nullptr;
        GLuint programID = 0;
        GLint deltaTime = -1;
        GLint minExposure = -1;
        GLint maxExposure = -1;
        GLint speedUp = -1;
        GLint speedDown = -1;
        GLint targetLuminance = -1;
        GLint reset = -1;
    };

    struct CompositeUniforms
    {
        Shader* shader = nullptr;
        GLuint programID = 0;
        GLint tonemapMode = -1;
        GLint gamma = -1;
        GLint dithering = -1;
        GLint autoExposure = -1;
        GLint exposure = -1;
        GLint temperature = -1;
        GLint tint = -1;
        GLint colorFilter = -1;
        GLint hueShift = -1;
        GLint brightness = -1;
        GLint contrast = -1;
        GLint saturation = -1;
        GLint bloomIntensity = -1;
        GLint chromaticAberrationEnabled = -1;
        GLint chromaticStrength = -1;
        GLint vignetteEnabled = -1;
        GLint vignetteColor = -1;
        GLint vignetteIntensity = -1;
        GLint vignetteSmoothness = -1;
        GLint vignetteRoundness = -1;
        GLint filmGrainEnabled = -1;
        GLint filmGrainIntensity = -1;
        GLint filmGrainResponse = -1;
        GLint time = -1;
        GLint sharpenEnabled = -1;
        GLint sharpenIntensity = -1;
        GLint pixelizeEnabled = -1;
        GLint pixelizeScale = -1;
        GLint posterizeEnabled = -1;
        GLint posterizeLevels = -1;
        GLint orderedDithering = -1;
        GLint fogEnabled = -1;
        GLint fogColor = -1;
        GLint fogDensity = -1;
        GLint fogStart = -1;
        GLint fogEnd = -1;
        GLint fogMode = -1;
        GLint lensFlareEnabled = -1;
        GLint lutEnabled = -1;
        GLint lutIntensity = -1;
    };

    struct FXAAUniforms
    {
        Shader* shader = nullptr;
        GLuint programID = 0;
        GLint fxaaEnabled = -1;
        GLint texelSize = -1;
    };

    struct SMAAUniforms
    {
        Shader* edgeShaders[4] = {};
        GLuint edgeProgramIDs[4] = {};
        GLint edgeRTMetrics[4] = { -1, -1, -1, -1 };

        Shader* blendShaders[4] = {};
        GLuint blendProgramIDs[4] = {};
        GLint blendRTMetrics[4] = { -1, -1, -1, -1 };

        Shader* neighborhoodShader = nullptr;
        GLuint neighborhoodProgramID = 0;
        GLint neighborhoodRTMetrics = -1;
    };

    void RefreshAutoExposureUniforms();
    void RefreshCompositeUniforms();
    void RefreshFXAAUniforms();
    void RefreshSMAAUniforms(SMAAQuality quality);
    void EnsureSMAAResources(uint32_t width, uint32_t height);

    Framebuffer m_Framebuffer;
    Framebuffer m_FXAAFramebuffer;
    Framebuffer m_SMAAEdgesFramebuffer;
    Framebuffer m_SMAABlendFramebuffer;

    GLuint m_SMAAAreaTex = 0;
    GLuint m_SMAASearchTex = 0;
    bool m_SMAAResourcesInitialized = false;

    GLuint m_AutoExposureSSBO = 0;
    bool m_FirstFrame = true;

    GLuint m_RegisteredFinalTex = 0;
    GLuint m_RegisteredFinalFBO = 0;
    GLuint m_FilteredFinalTex = 0;
    GLenum m_AppliedFilterMode = 0;
    GLuint m_ConfiguredLUTTexID = 0;

    AutoExposureUniforms m_AutoExposureUniforms;
    CompositeUniforms m_CompositeUniforms;
    FXAAUniforms m_FXAAUniforms;
    SMAAUniforms m_SMAAUniforms;
};

}
