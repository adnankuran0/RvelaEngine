#pragma once
#include "Asset/Types/MaterialData.h"
#include "Renderer/GPUShaderSet.h"
#include "Renderer/UniformBuffer.h"
#include <GLAD/gl.h>
#include <cstdint>
#include <memory>

namespace rv {

struct alignas(16) GPUMaterialUBOData
{
    glm::vec4 albedoColor{ 1.0f };
    glm::vec4 emissiveColorIntensity{ 0.0f }; // rgb = emissiveColor, a = emissiveIntensity
    glm::vec4 pbrParams{ 0.0f, 1.0f, 1.0f, 1.0f }; // x = metallic, y = roughness, z = ao, w = specular
    glm::vec4 surfaceParams{ 1.0f, 0.05f, 0.5f, 4.0f }; // x = normalScale, y = heightScale, z = alphaCutoff, w = triplanarSharpness
    glm::vec4 uvScaleOffset{ 1.0f, 1.0f, 0.0f, 0.0f }; // xy = UVScale, zw = UVOffset
    glm::uvec4 flags{ 0u }; // x = textureFlags, y = renderFlags, z = transparencyMode, w = billboardMode
    glm::vec4 sssParams{ 0.5f, 0.0f, 0.0f, 0.0f };
};

struct GPUMaterial
{
    static constexpr unsigned int MaterialUBOBinding = 3;

    uint64_t revision = 0;
    uint32_t sortId = 0;
    MaterialData data;
    GPUMaterialUBOData uboData;
    std::unique_ptr<UniformBuffer> ubo;

    GLuint albedoTexID = 0;
    GLuint normalTexID = 0;
    GLuint metallicTexID = 0;
    GLuint roughnessTexID = 0;
    GLuint aoTexID = 0;
    GLuint heightTexID = 0;
    GLuint armTexID = 0;
    GLuint emissiveTexID = 0;
    GLuint subsurfScatterTexID = 0;
    unsigned int samplerID = 0;
    uint64_t samplerSettingsHash = 0;

    Ref<ShaderAsset> customShaderAsset;
    std::shared_ptr<GPUShaderSet> customShaderSet;
    std::unordered_map<std::string, GLuint> customTextureIDs;

    bool usesAlbedoMap = false;
    bool usesNormalMap = false;
    bool usesMetallicMap = false;
    bool usesRoughnessMap = false;
    bool usesAOMap = false;
    bool usesHeightMap = false;
    bool usesARMMap = false;
    bool usesEmissiveMap = false;
    bool usesSubsurfScatterMap = false;

    void PackUBOData()
    {
        uboData.albedoColor = data.albedoColor;
        uboData.emissiveColorIntensity = glm::vec4(data.emissiveColor, data.emissiveIntensity);
        uboData.pbrParams = glm::vec4(data.metallic, data.roughness, data.ao, data.specular);
        uboData.surfaceParams = glm::vec4(data.normalScale, data.heightScale, data.alphaCutoff, data.triplanarSharpness);
        uboData.uvScaleOffset = glm::vec4(data.UVScale.x, data.UVScale.y, data.UVOffset.x, data.UVOffset.y);
        uboData.sssParams = glm::vec4(data.subsurfScatterStrength, 0.0f, 0.0f, 0.0f);

        uint32_t texFlags = 0;
        if (usesAlbedoMap) texFlags |= (1u << 0);
        if (usesNormalMap) texFlags |= (1u << 1);
        if (usesMetallicMap) texFlags |= (1u << 2);
        if (usesRoughnessMap) texFlags |= (1u << 3);
        if (usesAOMap) texFlags |= (1u << 4);
        if (usesHeightMap) texFlags |= (1u << 5);
        if (usesARMMap) texFlags |= (1u << 6);
        if (data.invertHeight) texFlags |= (1u << 7);
        if (usesEmissiveMap) texFlags |= (1u << 8);
        if (usesSubsurfScatterMap) texFlags |= (1u << 9);

        uint32_t rFlags = 0;
        if (data.shadingMode == ShadingMode::Unshaded) rFlags |= (1u << 0);
        if (data.receiveShadows) rFlags |= (1u << 1);
        if (data.useTriplanar) rFlags |= (1u << 2);
        if (data.useWorldTriplanar) rFlags |= (1u << 3);
        if (data.subsurfScatterEnabled) rFlags |= (1u << 4);
        if (data.subsurfScatterSkinMode) rFlags |= (1u << 5);

        uboData.flags = glm::uvec4(
            texFlags,
            rFlags,
            static_cast<uint32_t>(data.transparencyMode),
            static_cast<uint32_t>(data.billboardMode)
        );

        if (!ubo)
            ubo = std::make_unique<UniformBuffer>(sizeof(GPUMaterialUBOData), MaterialUBOBinding);
        ubo->SetData(0, sizeof(GPUMaterialUBOData), &uboData);
    }

    void BindUBO() const
    {
        if (ubo)
            ubo->Bind();
    }
};

}
