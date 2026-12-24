#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#define USE_MATERIAL_UBO
#include "Common/Camera.glsl"
#include "Common/Billboard.glsl"
#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"
#include "Common/Skinning.glsl"
#include "Common/VertexTBN.glsl"

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
out vec3 Tangent;
out vec3 LocalPos;
out vec3 LocalNormal;
flat out int v_InstanceIdx;

uniform mat4 model;
uniform mat3 normalMatrix;

void main()
{
    vec4 worldPos;
    vec3 N, T;

#ifdef SKELETAL
    v_InstanceIdx = -1;
    mat4 skinMatrix = ComputeSkinMatrix();
    vec4 localPos = skinMatrix * vec4(aPos, 1.0);
    mat3 skinMatrixIT = mat3(skinMatrix);
    vec3 localNormal = skinMatrixIT * aNormal;
    vec3 localTangent = skinMatrixIT * aTangent;

    worldPos = model * localPos;
    ComputeVertexNT(normalMatrix, mat3(model), localNormal, localTangent, N, T);
    LocalPos = localPos.xyz;
    LocalNormal = normalize(localNormal);
#else
    int instIdx = (u_UseInstancing != 0) ? GetInstanceIndex() : -1;
    v_InstanceIdx = instIdx;
    mat4 instModel = (instIdx >= 0) ? u_Instances[instIdx].model : model;
    mat3 instNormalMatrix = (instIdx >= 0) ? mat3(u_Instances[instIdx].normalMat4) : normalMatrix;

    if (billboardMode == 0)
    {
        worldPos = instModel * vec4(aPos, 1.0);
        ComputeVertexNT(instNormalMatrix, mat3(instModel), aNormal, aTangent, N, T);
    }
    else
    {
        BillboardTransform bb = CalculateBillboard(billboardMode, instModel, view, aPos, camPos);
        worldPos = bb.worldPos;
        N = normalize(bb.normal);
        T = normalize(bb.tangent);
    }
    LocalPos = aPos;
    LocalNormal = normalize(aNormal);
#endif

    FragPos = worldPos.xyz;
    Normal = N;
    Tangent = T;
    TexCoords = aTexCoords * UVScale + UVOffset;

    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 460 core
#define USE_MATERIAL_UBO

out vec4 FragColor;

in vec2 TexCoords;
in vec3 FragPos;
in vec3 Normal;
in vec3 Tangent;
in vec3 LocalPos;
in vec3 LocalNormal;
flat in int v_InstanceIdx;

#include "Common/Camera.glsl"
#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"
#include "Common/Parallax.glsl"
#include "Common/NormalMapping.glsl"
#include "Common/Lighting.glsl"
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D albedoMap;
layout(binding = 1) uniform sampler2D normalMap;
layout(binding = 2) uniform sampler2D metallicMap;
layout(binding = 3) uniform sampler2D roughnessMap;
layout(binding = 4) uniform sampler2D aoMap;
layout(binding = 12) uniform sampler2D armMap;
layout(binding = 18) uniform sampler2D emissiveMap;

uniform mat3 normalMatrix;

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
    if (v_InstanceIdx >= 0)
    {
        float fade = u_Instances[v_InstanceIdx].visibilityFade;
        if (fade < 1.0 && GetDitherThreshold(gl_FragCoord.xy) > fade) discard;
    }
    vec3 V = normalize(camPos - FragPos);
    vec3 N = normalize(Normal);
    if (!gl_FrontFacing) N = -N;

    mat3 TBN;
    bool needTBN = !useTriplanar && (useNormalMap || useHeightMap);
    if (needTBN)
    {
        TBN = BuildFragmentTBN(FragPos, TexCoords, Normal, Tangent, true);
        N = TBN[2];
    }

    vec4 albedoTex;
    vec3 emissiveTex = vec3(1.0);
    vec3 Nmap;
    float metallic;
    float roughnessMapValue;
    float materialAO;

    float pomHitDepth = 0.0;
    vec2 mappedTexCoords = TexCoords;
    vec2 ddx = vec2(0.0);
    vec2 ddy = vec2(0.0);

    if (useTriplanar)
    {
        vec3 triPos = useWorldTriplanar ? FragPos : LocalPos;
        vec3 triGeomNormal = useWorldTriplanar ? N : normalize(LocalNormal);
        vec3 triP = triPos * UVScale.x + vec3(UVOffset.x, UVOffset.y, 0.0);
        vec3 dPdx = dFdx(triP);
        vec3 dPdy = dFdy(triP);
        vec3 triWeights = GetTriplanarWeights(triGeomNormal, triplanarSharpness);

        albedoTex = useAlbedoMap ? SampleTriplanar(albedoMap, triP, triWeights, dPdx, dPdy) : vec4(1.0);
        emissiveTex = useEmissiveMap ? SampleTriplanar(emissiveMap, triP, triWeights, dPdx, dPdy).rgb : vec3(1.0);
        if (useARMMap)
        {
            vec3 arm = SampleTriplanar(armMap, triP, triWeights, dPdx, dPdy).rgb;
            materialAO = useAOMap ? SampleTriplanar(aoMap, triP, triWeights, dPdx, dPdy).r : (arm.r * aoValue);
            roughnessMapValue = arm.g;
            metallic = arm.b * metallicValue;
        }
        else
        {
            metallic = useMetallicMap ? SampleTriplanar(metallicMap, triP, triWeights, dPdx, dPdy).r : metallicValue;
            roughnessMapValue = useRoughnessMap ? SampleTriplanar(roughnessMap, triP, triWeights, dPdx, dPdy).r : 1.0;
            materialAO = useAOMap ? SampleTriplanar(aoMap, triP, triWeights, dPdx, dPdy).r : aoValue;
        }

        if (useNormalMap)
        {
            vec3 blendedNorm = SampleTriplanarNormal(normalMap, triP, triWeights, dPdx, dPdy, triGeomNormal, normalScale);
            mat3 effNormalMat = (v_InstanceIdx >= 0) ? mat3(u_Instances[v_InstanceIdx].normalMat4) : normalMatrix;
            Nmap = useWorldTriplanar ? blendedNorm : normalize(effNormalMat * blendedNorm);
        }
        else
        {
            Nmap = N;
        }
    }
    else
    {
        if (useHeightMap)
        {
            ddx = dFdx(TexCoords);
            ddy = dFdy(TexCoords);
            vec3 viewDirTS = transpose(TBN) * V;
            mappedTexCoords = parallaxOcclusionMapping(TexCoords, viewDirTS, ddx, ddy, pomHitDepth);
        }

        if (useAlbedoMap)
        {
            albedoTex = useHeightMap ? textureGrad(albedoMap, mappedTexCoords, ddx, ddy) : texture(albedoMap, mappedTexCoords);
        }
        else if (useHeightMap)
        {
            albedoTex = vec4(vec3(sampleHeightValue(mappedTexCoords, ddx, ddy)), 1.0);
        }
        else
        {
            albedoTex = vec4(1.0);
        }

        emissiveTex = useEmissiveMap
            ? (useHeightMap ? textureGrad(emissiveMap, mappedTexCoords, ddx, ddy).rgb : texture(emissiveMap, mappedTexCoords).rgb)
            : vec3(1.0);

        if (useARMMap)
        {
            vec3 arm = useHeightMap ? textureGrad(armMap, mappedTexCoords, ddx, ddy).rgb : texture(armMap, mappedTexCoords).rgb;
            materialAO = useAOMap
                ? (useHeightMap ? textureGrad(aoMap, mappedTexCoords, ddx, ddy).r : texture(aoMap, mappedTexCoords).r)
                : (arm.r * aoValue);
            roughnessMapValue = arm.g;
            metallic = arm.b * metallicValue;
        }
        else
        {
            metallic = useMetallicMap
                ? (useHeightMap ? textureGrad(metallicMap, mappedTexCoords, ddx, ddy).r : texture(metallicMap, mappedTexCoords).r)
                : metallicValue;
            roughnessMapValue = useRoughnessMap
                ? (useHeightMap ? textureGrad(roughnessMap, mappedTexCoords, ddx, ddy).r : texture(roughnessMap, mappedTexCoords).r)
                : 1.0;
            materialAO = useAOMap
                ? (useHeightMap ? textureGrad(aoMap, mappedTexCoords, ddx, ddy).r : texture(aoMap, mappedTexCoords).r)
                : aoValue;
        }

        if (useNormalMap)
        {
            vec2 nRG = useHeightMap ? textureGrad(normalMap, mappedTexCoords, ddx, ddy).rg : texture(normalMap, mappedTexCoords).rg;
            Nmap = normalize(TBN * UnpackNormalRG(nRG, normalScale));
        }
        else if (useHeightMap)
        {
            Nmap = normalize(TBN * getNormalFromHeightMap(mappedTexCoords, ddx, ddy, heightScale));
        }
        else
        {
            Nmap = N;
        }
    }

    vec4 fullAlbedo = albedoTex * albedoColor;
    vec3 albedo = fullAlbedo.rgb;
    float alpha = fullAlbedo.a;

    if (transparencyMode == 0)
    {
        alpha = 1.0;
    }
    else if (transparencyMode == 2 || transparencyMode == 3)
    {
        if (alpha < alphaCutoff) discard;
        alpha = 1.0;
    }

    vec3 emissive = emmisiveColor * emissiveTex * emmisiveIntensity;

    if (shadingMode == 1)
    {
        FragColor = vec4(albedo + emissive, alpha);
        return;
    }

    vec2 screenUV = gl_FragCoord.xy / windowSize;
    float roughness = clamp(roughnessValue * roughnessMapValue, 0.04, 1.0);

    if (shadingMode == 2)
    {
        float ssao = (transparencyMode == 1 || !useSSAO) ? 1.0 : mix(1.0, texture(ssaoTexture, screenUV).r, 0.25);
        float toonAO = materialAO * ssao;
        float viewDepth = (hasDirectionalLight == 1 && receiveShadows)
            ? abs(view[0][2] * FragPos.x + view[1][2] * FragPos.y + view[2][2] * FragPos.z + view[3][2])
            : 0.0;

        vec3 Lo = EvaluateDirectToonLighting(
            FragPos, Nmap, V, albedo, roughness,
            toonShadeColor, toonThreshold, toonSmoothness, toonSpecularStrength,
            toonRimColor, toonRimStrength, viewDepth, receiveShadows,
            shadowMap, pointShadowMap, spotShadowMap
        );

        vec3 gi = useIBL
            ? (texture(irradianceMap, Nmap).rgb * iblIntensity * 0.35)
            : (ambientColor * ambientIntensity);
        vec3 toonAmbient = gi * mix(albedo * toonShadeColor, albedo, 0.5) * toonAO;

        FragColor = vec4(toonAmbient + Lo + emissive, alpha);
        return;
    }

    float screenSpaceAO = (transparencyMode == 1 || !useSSAO) ? 1.0 : texture(ssaoTexture, screenUV).r;
    float ao = materialAO * screenSpaceAO;

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float viewDepth = 0.0;
    float extraDirShadow = 0.0;
    if (hasDirectionalLight == 1 && receiveShadows)
    {
        vec3 dirL = normalize(-directionalLight.direction.xyz);
        if (dot(Nmap, dirL) > 0.0)
        {
            viewDepth = abs(view[0][2] * FragPos.x + view[1][2] * FragPos.y + view[2][2] * FragPos.z + view[3][2]);
            if (useContactShadows)
                extraDirShadow = texture(contactShadowTexture, screenUV).r;

            if (useHeightMap && !useTriplanar && pomHitDepth > 0.02)
            {
                vec3 lightDirTS = transpose(TBN) * dirL;
                float pomShadow = calculateParallaxShadow(mappedTexCoords, pomHitDepth, lightDirTS, ddx, ddy, heightScale);
                extraDirShadow = max(extraDirShadow, 1.0 - pomShadow);
            }
        }
    }

    vec3 Lo = EvaluateDirectPBRLighting(
        FragPos, Nmap, V, albedo, metallic, roughness, F0, specularIntensity,
        viewDepth, receiveShadows, extraDirShadow,
        shadowMap, pointShadowMap, spotShadowMap
    );

    vec3 ambient = EvaluateAmbientIBL(
        FragPos, Nmap, V, albedo, metallic, roughness, F0, specularIntensity,
        ao, useIBL, iblIntensity, ambientColor, ambientIntensity,
        irradianceMap, prefilterMap, brdfLUT
    );

    FragColor = vec4(ambient + Lo + emissive, alpha);
}
