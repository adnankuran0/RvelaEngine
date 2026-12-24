#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include "Asset/AssetUUID.h"

namespace rv {

inline constexpr int MaxPointLights = 20;
inline constexpr int MaxSpotLights = 8;
inline constexpr int MaxShadowCascades = 4;

enum class ShadowFilterMode : uint8_t
{
    PCF = 0,
    PCSS = 1
};

enum class ShadowFilterQuality : uint8_t
{
    Low = 0,
    Medium = 1,
    High = 2
};

enum class DebugBufferMode : uint8_t
{
    None = 0,
    Normal,
    Depth,
    Roughness,
    Metallic,
    SSAO,
    SSGI,
    SSR,
    DirectionalShadow,
    SpotShadow,
    Bloom,
    BrightPass,
    EntityID,
    ScreenColor,
    ContactShadows,
    PointShadow,
    MotionBlur,
    LensFlare,
    Overdraw
};

enum class ShadingMode : uint8_t
{
    Lit = 0,
    Unshaded,
    Toon
};

enum class TransparencyMode : uint8_t
{
    Opaque = 0,
    Alpha,
    AlphaScissor,
    DepthPrepass
};

enum class BlendMode : uint8_t
{
    Mix = 0,
    Add,
    Subtract,
    Multiply
};

enum class CullMode : uint8_t
{
    Back = 0,
    Front,
    Disabled
};

enum class BillboardMode : uint8_t
{
    Disabled = 0,
    Spherical,
    Cylindrical
};

enum class TextureFilter : uint8_t
{
    Default = 0,
    Nearest = 1,
    Linear = 2,
    NearestMipmap = 3,
    LinearMipmap = 4
};

enum class TextureWrap : uint8_t
{
    Default = 0,
    Repeat = 1,
    MirroredRepeat = 2,
    ClampToEdge = 3,
    ClampToBorder = 4,
    MirroredClampToEdge = 5
};

enum class TextureAnisotropy : uint8_t
{
    Default = 0,
    Off = 1,
    Aniso2x = 2,
    Aniso4x = 3,
    Aniso8x = 4,
    Aniso16x = 5
};

enum class MinFilter : uint8_t
{
    NEAREST,
    LINEAR,
    NEAREST_MIPMAP_LINEAR,
    LINEAR_MIPMAP_LINEAR
};

enum class MagFilter : uint8_t
{
    NEAREST,
    LINEAR
};

enum class Wrap : uint8_t
{
    REPEAT,
    MIRRORED_REPEAT,
    CLAMP_TO_EDGE,
    CLAMP_TO_BORDER,
    MIRRORED_CLAMP_TO_EDGE
};

struct ResolvedSamplerDesc
{
    MinFilter minFilter = MinFilter::LINEAR_MIPMAP_LINEAR;
    MagFilter magFilter = MagFilter::LINEAR;
    Wrap wrap = Wrap::REPEAT;
    float anisotropy = 8.0f;
    float mipLodBias = 0.0f;

    bool operator==(const ResolvedSamplerDesc& o) const
    {
        return minFilter == o.minFilter &&
               magFilter == o.magFilter &&
               wrap == o.wrap &&
               anisotropy == o.anisotropy &&
               mipLodBias == o.mipLodBias;
    }
};

struct SamplerDesc
{
    TextureFilter filter = TextureFilter::Default;
    TextureWrap repeat = TextureWrap::Default;
    TextureAnisotropy aniso = TextureAnisotropy::Default;

    MinFilter minFilter = MinFilter::LINEAR_MIPMAP_LINEAR;
    MagFilter magFilter = MagFilter::LINEAR;
    Wrap wrap = Wrap::REPEAT;
    float anisotropy = 8.0f;

    bool operator==(const SamplerDesc& o) const
    {
        return filter == o.filter &&
               repeat == o.repeat &&
               aniso == o.aniso &&
               minFilter == o.minFilter &&
               magFilter == o.magFilter &&
               wrap == o.wrap &&
               anisotropy == o.anisotropy;
    }

    ResolvedSamplerDesc Resolve() const;
};

enum class ShaderUniformType : uint8_t
{
    Float = 0,
    Int,
    Bool,
    Vec2,
    Vec3,
    Vec4,
    Color3,
    Color4,
    Texture2D
};

enum class EngineTextureType : uint8_t
{
    None = 0,
    Screen,
    Depth,
    Normal
};

struct ShaderRenderModes
{
    bool hasCullMode = false;
    CullMode cullMode = CullMode::Back;

    bool hasBlendMode = false;
    BlendMode blendMode = BlendMode::Mix;

    bool depthTestDisabled = false;
    bool depthDrawDisabled = false;
    bool depthDrawAlways = false;

    bool wireframe = false;
};

struct ShaderUniformDef
{
    std::string name;
    std::string displayName;
    ShaderUniformType type = ShaderUniformType::Float;
    EngineTextureType engineTexture = EngineTextureType::None;
    float floatVal = 0.0f;
    int intVal = 0;
    bool boolVal = false;
    glm::vec2 vec2Val{ 0.0f };
    glm::vec3 vec3Val{ 0.0f };
    glm::vec4 vec4Val{ 0.0f };
    AssetUUID textureUUID = AssetUUID::Invalid();
    bool hasRange = false;
    float minVal = 0.0f;
    float maxVal = 1.0f;

    bool hasCustomSampler = false;
    SamplerDesc samplerDesc{};
};

struct CustomUniformValue
{
    ShaderUniformType type = ShaderUniformType::Float;
    float floatVal = 0.0f;
    int intVal = 0;
    bool boolVal = false;
    glm::vec2 vec2Val{ 0.0f };
    glm::vec3 vec3Val{ 0.0f };
    glm::vec4 vec4Val{ 0.0f };
    AssetUUID textureUUID = AssetUUID::Invalid();
};

}
