#shader vertex
#version 460 core
invariant gl_Position;

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"
#include "Common/TreeCommon.glsl"
#include "Common/VertexTBN.glsl"

uniform uint u_InstanceOffset;
uniform vec2 UVScale;
uniform vec2 UVOffset;

out vec3 v_WorldPos;
out vec3 v_WorldNormal;
out vec3 v_WorldTangent;
out vec2 v_UV;
out float v_Fade;
#ifdef RV_PROP_BLEND
flat out vec3 v_GroundBlend;
#endif

void main()
{
    TreeInstanceGPU inst = b_TreeInstances[u_InstanceOffset + uint(gl_InstanceID)];
    mat4 model = inst.model;
    v_Fade = inst.fadePad.x;
#ifdef RV_PROP_BLEND
    v_GroundBlend = inst.fadePad.yzw;
#endif

    vec4 worldPos = model * vec4(aPos, 1.0);
    mat3 m3 = mat3(model);
    vec3 N, T;
    ComputeVertexNT(transpose(inverse(m3)), m3, aNormal, aTangent, N, T);

    v_WorldPos = worldPos.xyz;
    v_WorldNormal = N;
    v_WorldTangent = T;
    v_UV = aTexCoords * UVScale + UVOffset;

    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 460 core
#ifdef RV_TREE_EARLY_Z
layout(early_fragment_tests) in;
#endif

out vec4 FragColor;

in vec3 v_WorldPos;
in vec3 v_WorldNormal;
in vec3 v_WorldTangent;
in vec2 v_UV;
in float v_Fade;

#include "Common/Camera.glsl"
#include "Common/Lighting.glsl"
#include "Common/NormalMapping.glsl"
#ifdef RV_PROP_BLEND
#include "Common/TreeGroundBlend.glsl"
#endif
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D albedoMap;
layout(binding = 1) uniform sampler2D normalMap;
layout(binding = 2) uniform sampler2D metallicMap;
layout(binding = 3) uniform sampler2D roughnessMap;
layout(binding = 4) uniform sampler2D aoMap;
layout(binding = 12) uniform sampler2D armMap;

uniform bool useAlbedoMap;
uniform bool useNormalMap;
uniform bool useMetallicMap;
uniform bool useRoughnessMap;
uniform bool useAOMap;
uniform bool useARMMap;

uniform vec4 albedoColor;
uniform float metallicValue;
uniform float roughnessValue;
uniform float aoValue;
uniform float normalScale;
uniform int transparencyMode;
uniform float alphaCutoff;
uniform bool receiveShadows;
uniform bool useToonShading;
uniform vec3 toonShadeColor;
uniform float toonThreshold;
uniform float toonSmoothness;
uniform float toonSpecularStrength;
uniform vec3 toonRimColor;
uniform float toonRimStrength;

uniform vec3 ambientColor;
uniform float ambientIntensity;

layout(binding = 6) uniform sampler2DArray shadowMap;
layout(binding = 7) uniform samplerCubeArray pointShadowMap;
layout(binding = 13) uniform sampler2DArray spotShadowMap;

layout(binding = 8) uniform samplerCube irradianceMap;
layout(binding = 9) uniform samplerCube prefilterMap;
layout(binding = 10) uniform sampler2D brdfLUT;

layout(binding = 11) uniform sampler2D ssaoTexture;
uniform bool useSSAO;

layout(binding = 17) uniform sampler2D contactShadowTexture;
uniform bool useContactShadows;

uniform bool useIBL;
uniform float iblIntensity;

void main()
{
    if (v_Fade < 1.0 && GetDitherThreshold(gl_FragCoord.xy) > v_Fade)
        discard;

    vec4 albTex = useAlbedoMap ? texture(albedoMap, v_UV) : vec4(1.0);
    vec4 fullAlbedo = albTex * albedoColor;
    if (transparencyMode > 0 && fullAlbedo.a < alphaCutoff)
        discard;

    vec3 albedo = fullAlbedo.rgb;
    mat3 TBN = BuildFastTBN(v_WorldNormal, v_WorldTangent, true);
    vec3 Nmap = useNormalMap
        ? normalize(TBN * UnpackNormalRG(texture(normalMap, v_UV).rg, normalScale))
        : TBN[2];

    float matAO = aoValue;
    float roughTex = 1.0;
    float metallic = metallicValue;

    if (useARMMap)
    {
        vec3 arm = texture(armMap, v_UV).rgb;
        matAO = useAOMap ? texture(aoMap, v_UV).r : (arm.r * aoValue);
        roughTex = arm.g;
        metallic = arm.b * metallicValue;
    }
    else
    {
        if (useRoughnessMap) roughTex = texture(roughnessMap, v_UV).r;
        if (!useToonShading && useMetallicMap) metallic = texture(metallicMap, v_UV).r;
        if (useAOMap)        matAO = texture(aoMap, v_UV).r;
    }

    vec2 screenUV = gl_FragCoord.xy / windowSize;
    float roughness = clamp(roughnessValue * roughTex, 0.04, 1.0);
#ifdef RV_PROP_BLEND
    BlendTreeGround(v_WorldPos, albedo, Nmap, roughness, metallic, matAO);
#endif
    vec3 V = normalize(camPos - v_WorldPos);
    float viewDepth = abs(view[0][2] * v_WorldPos.x + view[1][2] * v_WorldPos.y + view[2][2] * v_WorldPos.z + view[3][2]);

    if (useToonShading)
    {
        float ssao = (transparencyMode == 1 || !useSSAO) ? 1.0 : mix(1.0, texture(ssaoTexture, screenUV).r, 0.25);
        vec3 Lo = EvaluateDirectToonLighting(
            v_WorldPos, Nmap, V, albedo, roughness,
            toonShadeColor, toonThreshold, toonSmoothness, toonSpecularStrength,
            toonRimColor, toonRimStrength, viewDepth, receiveShadows,
            shadowMap, pointShadowMap, spotShadowMap
        );

        vec3 gi = useIBL
            ? (texture(irradianceMap, Nmap).rgb * iblIntensity * 0.35)
            : (ambientColor * ambientIntensity);
        vec3 toonAmbient = gi * mix(albedo * toonShadeColor, albedo, 0.5) * (matAO * ssao);
        FragColor = vec4(toonAmbient + Lo, 1.0);
        return;
    }

    float screenAO = useSSAO ? texture(ssaoTexture, screenUV).r : 1.0;
    float ao = matAO * screenAO;

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float extraDirShadow = (useContactShadows && receiveShadows) ? texture(contactShadowTexture, screenUV).r : 0.0;

    vec3 Lo = EvaluateDirectPBRLighting(
        v_WorldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
        viewDepth, receiveShadows, extraDirShadow,
        shadowMap, pointShadowMap, spotShadowMap
    );

    vec3 ambient = EvaluateAmbientIBL(
        v_WorldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
        ao, useIBL, iblIntensity, ambientColor, ambientIntensity,
        irradianceMap, prefilterMap, brdfLUT
    );

    FragColor = vec4(ambient + Lo, 1.0);
}
