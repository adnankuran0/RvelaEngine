#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#define RVELA_CUSTOM_VS
#include "Common/Camera.glsl"
#include "Common/Skinning.glsl"
#include "Common/VertexTBN.glsl"
#include "Common/CustomShaderMacros.glsl"
#include "Common/CustomGrassInstancing.glsl"

out vec2 TexCoords;
out vec3 WorldPos;
out vec3 WorldNormal;
out vec3 Tangent;
out vec3 Bitangent;
out vec3 LocalPos;
out vec3 LocalNormal;

uniform mat4 model;
uniform mat3 normalMatrix;
uniform float u_Time;
uniform vec2 UVScale;
uniform vec2 UVOffset;

#ifdef GRASS_INSTANCED
out float v_GrassFade;
#endif

// === USER_GLOBALS_VERTEX ===

void main()
{
    vec3 VERTEX = aPos;
    vec3 NORMAL = aNormal;
    vec3 TANGENT = aTangent;
    vec3 rawB = cross(aNormal, aTangent);
    vec3 BINORMAL = (dot(rawB, rawB) > 1e-6) ? normalize(rawB) : vec3(0.0, 0.0, 1.0);
    vec3 BITANGENT = BINORMAL;
    vec2 UV = aTexCoords;
    vec4 COLOR = vec4(1.0);
    vec4 POSITION = vec4(0.0);

#ifdef GRASS_INSTANCED
    mat4 grassModel;
    mat3 grassNormalMatrix;
    BuildCustomGrassMatrices(b_Instances[gl_InstanceID], grassModel, grassNormalMatrix, v_GrassFade);
    #undef MODEL_MATRIX
    #undef MODEL
    #define MODEL_MATRIX grassModel
    #define MODEL grassModel
#endif

    // === USER_VERTEX_CODE ===

    vec4 worldPos;
    vec3 N, T;

#ifdef GRASS_INSTANCED
    worldPos = grassModel * vec4(VERTEX, 1.0);
    ComputeVertexNT(grassNormalMatrix, mat3(grassModel), NORMAL, TANGENT, N, T);
    LocalPos = VERTEX;
    LocalNormal = normalize(NORMAL);
#elif defined(SKELETAL)
    mat4 skinMatrix = ComputeSkinMatrix();
    vec4 skinnedPos = skinMatrix * vec4(VERTEX, 1.0);
    mat3 skinMatrixIT = mat3(skinMatrix);
    vec3 skinnedNormal = skinMatrixIT * NORMAL;
    vec3 skinnedTangent = skinMatrixIT * TANGENT;

    worldPos = model * skinnedPos;
    ComputeVertexNT(normalMatrix, mat3(model), skinnedNormal, skinnedTangent, N, T);
    LocalPos = skinnedPos.xyz;
    LocalNormal = normalize(skinnedNormal);
#else
    worldPos = model * vec4(VERTEX, 1.0);
    ComputeVertexNT(normalMatrix, mat3(model), NORMAL, TANGENT, N, T);
    LocalPos = VERTEX;
    LocalNormal = normalize(NORMAL);
#endif

    WorldPos = worldPos.xyz;
    WorldNormal = N;
    Tangent = T;
    Bitangent = (dot(T, T) > 1e-6) ? normalize(cross(N, T)) : vec3(0.0, 0.0, 1.0);
    TexCoords = UV * UVScale + UVOffset;

    gl_Position = (POSITION == vec4(0.0)) ? (projection * view * worldPos) : POSITION;
}

#shader fragment
#version 460 core

layout(location = 0) out vec3 gNormal;
layout(location = 1) out float gRoughness;
layout(location = 2) out float gMetallic;
layout(location = 3) out uint gEntityID;

uniform uint u_EntityID;

in vec2 TexCoords;
in vec3 WorldPos;
in vec3 WorldNormal;
in vec3 Tangent;
in vec3 Bitangent;
in vec3 LocalPos;
in vec3 LocalNormal;

#define RVELA_CUSTOM_FS
#define RVELA_CUSTOM_FS_WORLDPOS
#include "Common/Camera.glsl"
#include "Common/CustomShaderMacros.glsl"
#include "Common/Dither.glsl"

uniform mat4 model;
uniform mat3 normalMatrix;
uniform float u_Time;
uniform vec2 UVScale;
uniform vec2 UVOffset;

layout(binding = 16) uniform sampler2D u_EngineScreenTexture;
layout(binding = 17) uniform sampler2D u_EngineDepthTexture;
layout(binding = 18) uniform sampler2D u_EngineNormalTexture;

#define SCREEN_TEXTURE u_EngineScreenTexture
#define DEPTH_TEXTURE u_EngineDepthTexture
#define NORMAL_TEXTURE u_EngineNormalTexture

#ifdef GRASS_INSTANCED
in float v_GrassFade;
#endif

// === USER_GLOBALS_FRAGMENT ===

void main()
{
#ifdef GRASS_INSTANCED
    if (v_GrassFade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_GrassFade) discard;
#endif
    vec3 VERTEX = WorldPos;
    vec3 baseNormal = normalize(WorldNormal);
    vec3 baseTangent = (dot(Tangent, Tangent) > 1e-6) ? normalize(Tangent) : vec3(1.0, 0.0, 0.0);
    if (!gl_FrontFacing)
    {
        baseNormal = -baseNormal;
        baseTangent = -baseTangent;
    }
    vec3 baseBitangent = (dot(Bitangent, Bitangent) > 1e-6) ? normalize(Bitangent) : normalize(cross(baseNormal, baseTangent));

    vec3 NORMAL = baseNormal;
    vec3 TANGENT = baseTangent;
    vec3 BINORMAL = baseBitangent;
    vec3 BITANGENT = baseBitangent;
    vec2 UV = TexCoords;
    vec4 COLOR = vec4(1.0);

    vec3 ALBEDO = vec3(1.0);
    float ALPHA = 1.0;
    float ALPHA_SCISSOR = 0.0;
    float METALLIC = 0.0;
    float ROUGHNESS = 1.0;
    float SPECULAR = 0.5;
    vec3 EMISSION = vec3(0.0);
    float AO = 1.0;
    vec3 NORMAL_MAP = vec3(0.5, 0.5, 1.0);
    float NORMAL_MAP_DEPTH = 1.0;

    mat3 v_TBN = mat3(baseTangent, baseBitangent, baseNormal);

    // === USER_FRAGMENT_CODE ===

    if (ALPHA_SCISSOR > 0.0 && ALPHA < ALPHA_SCISSOR)
        discard;

    vec3 finalWorldNormal = baseNormal;
    if (NORMAL_MAP != vec3(0.5, 0.5, 1.0))
    {
        vec3 nMap = NORMAL_MAP * 2.0 - 1.0;
        nMap.xy *= NORMAL_MAP_DEPTH;
        finalWorldNormal = normalize(v_TBN * nMap);
    }
    else if (NORMAL != baseNormal)
    {
        finalWorldNormal = normalize(NORMAL);
    }

    gNormal = normalize(mat3(view) * finalWorldNormal);
    gRoughness = clamp(ROUGHNESS, 0.04, 1.0);
    gMetallic = clamp(METALLIC, 0.0, 1.0);
    gEntityID = u_EntityID;
}
