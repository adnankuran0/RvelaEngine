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

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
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
#elif defined(SKELETAL)
    mat4 skinMatrix = ComputeSkinMatrix();
    vec4 localPos = skinMatrix * vec4(VERTEX, 1.0);
    mat3 skinMatrixIT = mat3(skinMatrix);
    worldPos = model * localPos;
    ComputeVertexNT(normalMatrix, mat3(model), skinMatrixIT * NORMAL, skinMatrixIT * TANGENT, N, T);
#else
    worldPos = model * vec4(VERTEX, 1.0);
    ComputeVertexNT(normalMatrix, mat3(model), NORMAL, TANGENT, N, T);
#endif

    FragPos = worldPos.xyz;
    Normal = N;
    Tangent = T;
    Bitangent = (dot(T, T) > 1e-6) ? normalize(cross(N, T)) : vec3(0.0, 0.0, 1.0);
    LocalPos = VERTEX;
    LocalNormal = normalize(NORMAL);
    TexCoords = UV * UVScale + UVOffset;

    vec4 defaultPosition = projection * view * worldPos;
    gl_Position = (POSITION == vec4(0.0)) ? defaultPosition : POSITION;
}

#shader fragment
#version 460 core

out vec4 FragColor;

in vec2 TexCoords;
in vec3 FragPos;
in vec3 Normal;
in vec3 Tangent;
in vec3 Bitangent;
in vec3 LocalPos;
in vec3 LocalNormal;

#define RVELA_CUSTOM_FS
#include "Common/Camera.glsl"
#include "Common/Lighting.glsl"
#include "Common/CustomShaderMacros.glsl"
#include "Common/Dither.glsl"

uniform mat4 model;
uniform mat3 normalMatrix;
uniform float u_Time;

uniform vec3 ambientColor;
uniform float ambientIntensity;
uniform bool receiveShadows;

layout(binding = 6) uniform sampler2DArray shadowMap;
layout(binding = 7) uniform samplerCubeArray pointShadowMap;
layout(binding = 13) uniform sampler2DArray spotShadowMap;
layout(binding = 8) uniform samplerCube irradianceMap;
layout(binding = 9) uniform samplerCube prefilterMap;
layout(binding = 10) uniform sampler2D brdfLUT;
layout(binding = 11) uniform sampler2D ssaoTexture;
uniform bool useSSAO;
uniform bool useIBL;
uniform float iblIntensity;

layout(binding = 14) uniform sampler2D u_EngineScreenTexture;
layout(binding = 15) uniform sampler2D u_EngineDepthTexture;
layout(binding = 16) uniform sampler2D u_EngineNormalTexture;
layout(binding = 17) uniform sampler2D contactShadowTexture;
uniform bool useContactShadows;

#define SCREEN_TEXTURE u_EngineScreenTexture
#define DEPTH_TEXTURE u_EngineDepthTexture
#define NORMAL_TEXTURE u_EngineNormalTexture
#define CONTACT_SHADOW_TEXTURE contactShadowTexture

#ifdef GRASS_INSTANCED
in float v_GrassFade;
#endif

// === USER_GLOBALS_FRAGMENT ===

void main()
{
#ifdef GRASS_INSTANCED
    if (v_GrassFade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_GrassFade) discard;
#endif
    vec3 VERTEX = FragPos;
    vec3 NORMAL = normalize(Normal);
    vec3 TANGENT = (dot(Tangent, Tangent) > 1e-6) ? normalize(Tangent) : vec3(1.0, 0.0, 0.0);
    if (!gl_FrontFacing)
    {
        NORMAL = -NORMAL;
        TANGENT = -TANGENT;
    }
    vec3 BINORMAL = (dot(Bitangent, Bitangent) > 1e-6) ? normalize(Bitangent) : normalize(cross(NORMAL, TANGENT));
    vec3 BITANGENT = BINORMAL;
    vec2 UV = TexCoords;

    vec3 ALBEDO = vec3(1.0);
    float ALPHA = 1.0;
    float ALPHA_SCISSOR = 0.0;
    float METALLIC = 0.0;
    float ROUGHNESS = 1.0;
    float SPECULAR = 0.5;
    vec3 EMISSION = vec3(0.0);
    float AO = 1.0;
    vec3 NORMAL_MAP = vec3(0.0, 0.0, 1.0);

    // === USER_FRAGMENT_CODE ===

    if (ALPHA_SCISSOR > 0.0 && ALPHA < ALPHA_SCISSOR) discard;

#ifdef RVELA_UNLIT
    FragColor = vec4(ALBEDO + EMISSION, ALPHA);
#else
    vec3 N = NORMAL;
    vec3 T = normalize(TANGENT - dot(TANGENT, N) * N);
    vec3 B = normalize(cross(N, T));
    vec3 Nmap = N;
    vec3 nmDelta = NORMAL_MAP - vec3(0.0, 0.0, 1.0);
    if (dot(nmDelta, nmDelta) > 0.0001)
    {
        Nmap = normalize(mat3(T, B, N) * normalize(NORMAL_MAP));
    }

    vec2 screenUV = gl_FragCoord.xy / windowSize;
    float roughness = clamp(ROUGHNESS, 0.04, 1.0);
    float screenSpaceAO = useSSAO ? texture(ssaoTexture, screenUV).r : 1.0;
    float ao = AO * screenSpaceAO;
    vec3 V = normalize(camPos - FragPos);
    vec3 F0 = mix(vec3(0.04), ALBEDO, METALLIC);

    float viewDepth = abs(view[0][2] * FragPos.x + view[1][2] * FragPos.y + view[2][2] * FragPos.z + view[3][2]);
    float extraDirShadow = (useContactShadows && receiveShadows) ? texture(contactShadowTexture, screenUV).r : 0.0;

    vec3 Lo = EvaluateDirectPBRLighting(
        FragPos, Nmap, V, ALBEDO, METALLIC, roughness, F0, SPECULAR,
        viewDepth, receiveShadows, extraDirShadow,
        shadowMap, pointShadowMap, spotShadowMap
    );

    vec3 ambient = EvaluateAmbientIBL(
        FragPos, Nmap, V, ALBEDO, METALLIC, roughness, F0, SPECULAR,
        ao, useIBL, iblIntensity, ambientColor, ambientIntensity,
        irradianceMap, prefilterMap, brdfLUT
    );

    FragColor = vec4(ambient + Lo + EMISSION, ALPHA);
#endif
}
