#pragma once

#include <glm/glm.hpp>
#include <string>
#include <vector>
#include "GLAD/gl.h"
#include "Core/Path.h"
#include "Shader.h"
#include "Asset/AssetUUID.h"
#include "Renderer/DynamicSky.h"
#include "Renderer/UniformBuffer.h"
#include <memory>

namespace rv {

    class Skybox
    {
    public:
        Skybox();
        ~Skybox();
        Skybox(const Skybox&) = delete;
        Skybox& operator=(const Skybox&) = delete;

        void Init(const std::vector<Path>& faces);
        void InitHDR(const AssetUUID& uuid);
        void InitHDR(const Path& hdrFilePath);
        void ClearHDR();
        void ClearDynamicSky();

        void SetSkyMode(SkyMode mode) { m_SkyMode = mode; }
        SkyMode GetSkyMode() const { return m_SkyMode; }

        void Render(const glm::mat4& projection, const glm::mat4& view, GLuint screenFBO);
        void RenderDynamicSky(const glm::mat4& projection, const glm::mat4& view, GLuint screenFBO,
                              const DynamicSkySettings& settings, const DynamicSkyState& state);
        void UpdateDynamicSkyIBL(const DynamicSkySettings& settings, const DynamicSkyState& state,
                                 float dt, bool forceUpdate = false);
        void InvalidateDynamicSkyIBL() { m_DynamicIBLDirty = true; }

        GLuint ConvertEquirectangularToCubemap(GLuint hdrTexture);
        GLuint LoadHDRTexture(const Path& hdrPath);

        inline GLuint GetEnvironmentMap() const { return (m_SkyMode == SkyMode::DynamicSky) ? m_DynamicCubemap : skyboxTexture; }
        inline GLuint GetIrradianceMap() const { return (m_SkyMode == SkyMode::DynamicSky) ? m_DynamicIrradianceMap : irradianceMap; }
        inline GLuint GetPrefilterMap() const { return (m_SkyMode == SkyMode::DynamicSky) ? m_DynamicPrefilterMap : prefilterMap; }
        inline GLuint GetBRDFLUTTexture() const { return brdfLUTTexture; }

        inline bool HasIBLMaps() const { return GetIrradianceMap() != 0 && GetPrefilterMap() != 0 && brdfLUTTexture != 0; }
        inline int GetPrefilterMaxMipLevels() const { return prefilterMaxMipLevels; }
        const AssetUUID& GetHDRUUID() const { return m_HDRUUID; }
        Path& GetPath() { return m_Path; }
    private:
        SkyMode m_SkyMode = SkyMode::DynamicSky;
        GLuint skyboxTexture = 0;

        GLuint irradianceMap = 0;
        GLuint prefilterMap = 0;
        GLuint brdfLUTTexture = 0;

        // Dynamic sky GPU resources
        GLuint m_DynamicCubemap = 0;
        GLuint m_DynamicIrradianceMap = 0;
        GLuint m_DynamicPrefilterMap = 0;
        GLuint m_DynamicCaptureFBO = 0;
        GLuint m_DynamicCaptureRBO = 0;
        std::unique_ptr<UniformBuffer> m_DynamicSkyUBO;
        bool m_DynamicIBLDirty = true;
        glm::vec3 m_LastIBLSunDir = glm::vec3(0.0f);
        glm::vec3 m_LastIBLMoonDir = glm::vec3(0.0f);
        float m_IBLUpdateTimer = 0.0f;
        static constexpr int DYNAMIC_CUBEMAP_SIZE = 128;

        int prefilterMaxMipLevels = 0;
        static constexpr int IRRADIANCE_SIZE = 32;
        static constexpr int PREFILTER_SIZE = 128;
        static constexpr int BRDF_LUT_SIZE = 512;
        Path m_Path;
        AssetUUID m_HDRUUID = AssetUUID::Invalid();
        GLuint loadCubemap(const std::vector<Path>& faces);
        void GenerateIBLMaps();
        void GenerateIrradianceMap();
        void GeneratePrefilterMap();
        void GenerateBRDFLUT();
        void SetupCaptureFBO(GLuint& captureFBO, GLuint& captureRBO, int size);
        void BindDynamicSkyUniforms(Shader& shader, const DynamicSkySettings& settings,
                                    const DynamicSkyState& state, bool isIBLCapture);
        void EnsureDynamicSkyResources();
    };

}