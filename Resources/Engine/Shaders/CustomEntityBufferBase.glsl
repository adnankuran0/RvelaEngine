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

out vec2 TexCoords;
out vec3 WorldPos;
out vec3 WorldNormal;
out vec3 Tangent;
out vec3 Bitangent;

uniform mat4 model;
uniform mat3 normalMatrix;
uniform float u_Time;
uniform vec2 UVScale;
uniform vec2 UVOffset;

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

    // === USER_VERTEX_CODE ===

    vec4 worldPos;
    vec3 N, T;

#ifdef SKELETAL
    mat4 skinMatrix = ComputeSkinMatrix();
    vec4 skinnedPos = skinMatrix * vec4(VERTEX, 1.0);
    mat3 skinMatrixIT = mat3(skinMatrix);
    worldPos = model * skinnedPos;
    ComputeVertexNT(normalMatrix, mat3(model), skinMatrixIT * NORMAL, skinMatrixIT * TANGENT, N, T);
#else
    worldPos = model * vec4(VERTEX, 1.0);
    ComputeVertexNT(normalMatrix, mat3(model), NORMAL, TANGENT, N, T);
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

in vec2 TexCoords;
in vec3 WorldPos;
in vec3 WorldNormal;
in vec3 Tangent;
in vec3 Bitangent;

layout(location = 0) out uint outID;

#define RVELA_CUSTOM_FS
#define RVELA_CUSTOM_FS_WORLDPOS
#include "Common/Camera.glsl"
#include "Common/CustomShaderMacros.glsl"

uniform uint u_EntityID;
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

// === USER_GLOBALS_FRAGMENT ===

void main()
{
    vec3 VERTEX = WorldPos;
    vec3 NORMAL = WorldNormal;
    vec3 TANGENT = Tangent;
    vec3 BINORMAL = Bitangent;
    vec3 BITANGENT = Bitangent;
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

    mat3 v_TBN = mat3(Tangent, Bitangent, WorldNormal);

    // === USER_FRAGMENT_CODE ===

    if (ALPHA_SCISSOR > 0.0 && ALPHA < ALPHA_SCISSOR)
        discard;

    outID = u_EntityID;
}
