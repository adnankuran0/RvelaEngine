#pragma once
#include "Asset/AssetUUID.h"
#include "Core/GraphicsTypes.h"
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

namespace rv {

enum class MatField : uint8_t
{
    AlbedoColor = 0,
    EmissiveColor,
    EmissiveIntensity,
    Metallic,
    Specular,
    Roughness,
    AO,
    NormalScale,
    HeightScale,
    InvertHeight,
    UVScale,
    UVOffset,
    AlbedoTex,
    NormalTex,
    MetallicTex,
    RoughnessTex,
    AOTex,
    HeightTex,
    ARMTex,
    UseARMMap,
    EmissiveTex,
    TransparencyMode,
    BlendMode,
    CullMode,
    AlphaCutoff,
    ShadingMode,
    ReceiveShadows,
    BillboardMode,
    UseTriplanar,
    UseWorldTriplanar,
    TriplanarSharpness,
    CustomShader,
    TextureFilterMode,
    TextureWrapMode,
    TextureAnisotropyMode,
    HasOutline,
    OutlineColor,
    OutlineWidth,
    OutlineFixedSize,
    OutlineXRay,
    SubsurfScatterEnabled,
    SubsurfScatterStrength,
    SubsurfScatterSkinMode,
    SubsurfScatterTex,
    COUNT
};

struct MaterialData
{
    AssetUUID customShaderUUID = AssetUUID::Invalid();
    std::unordered_map<std::string, CustomUniformValue> customUniforms;

    AssetUUID albedoTextureUUID = AssetUUID::Invalid();
    AssetUUID normalTextureUUID = AssetUUID::Invalid();
    AssetUUID metallicTextureUUID = AssetUUID::Invalid();
    AssetUUID roughnessTextureUUID = AssetUUID::Invalid();
    AssetUUID aoTextureUUID = AssetUUID::Invalid();
    AssetUUID heightTextureUUID = AssetUUID::Invalid();
    AssetUUID armTextureUUID = AssetUUID::Invalid();
    AssetUUID emissiveTextureUUID = AssetUUID::Invalid();
    AssetUUID subsurfScatterTextureUUID = AssetUUID::Invalid();

    ShadingMode shadingMode = ShadingMode::Lit;
    bool receiveShadows = true;

    TransparencyMode transparencyMode = TransparencyMode::Opaque;
    BlendMode blendMode = BlendMode::Mix;
    CullMode cullMode = CullMode::Back;
    float alphaCutoff = 0.5f;

    BillboardMode billboardMode = BillboardMode::Disabled;

    glm::vec4 albedoColor = glm::vec4(1.0f);
    glm::vec3 emissiveColor = glm::vec3(0.0f);
    float emissiveIntensity = 0.0f;
    float metallic = 0.0f;
    float specular = 1.0f;
    float roughness = 1.0f;
    float ao = 1.0f;
    float normalScale = 1.0f;
    float heightScale = 0.05f;
    bool invertHeight = false;
    glm::vec2 UVScale = glm::vec2(1.0f);
    glm::vec2 UVOffset = glm::vec2(0.0f);
    bool useTriplanar = false;
    bool useWorldTriplanar = false;
    float triplanarSharpness = 4.0f;

    bool useAlbedoMap = false;
    bool useNormalMap = false;
    bool useMetallicMap = false;
    bool useRoughnessMap = false;
    bool useAOMap = false;
    bool useHeightMap = false;
    bool useARMMap = false;
    bool useEmissiveMap = false;
    bool useSubsurfScatterMap = false;

    bool subsurfScatterEnabled = false;
    float subsurfScatterStrength = 0.5f;
    bool subsurfScatterSkinMode = false;

    SamplerDesc samplerDesc;

    bool hasOutline = false;
    glm::vec4 outlineColor = glm::vec4(1.0f, 0.7f, 0.1f, 1.0f);
    float outlineWidth = 2.0f;
    bool outlineFixedSize = true;
    bool outlineXRay = false;
};

}
