#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#define USE_MATERIAL_UBO
#include "Common/Camera.glsl"
#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"
#include "Common/Skinning.glsl"
#include "Common/Billboard.glsl"
#include "Common/VertexTBN.glsl"

uniform mat4 model;
uniform mat3 normalMatrix;

out vec2 TexCoords;
out vec3 WorldPos;
out vec3 WorldNormal;
out vec3 Tangent;
out vec3 LocalPos;
out vec3 LocalNormal;
flat out int v_InstanceIdx;

void main()
{
    vec4 worldPos;
    vec3 N, T;

#ifdef SKELETAL
    v_InstanceIdx = -1;
    mat4 skinMatrix = ComputeSkinMatrix();
    vec4 skinnedPos = skinMatrix * vec4(aPos, 1.0);
    mat3 skinMatrixIT = mat3(skinMatrix);
    vec3 skinnedNormal = skinMatrixIT * aNormal;
    vec3 skinnedTangent = skinMatrixIT * aTangent;

    worldPos = model * skinnedPos;
    ComputeVertexNT(normalMatrix, mat3(model), skinnedNormal, skinnedTangent, N, T);
    LocalPos = skinnedPos.xyz;
    LocalNormal = normalize(skinnedNormal);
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

    WorldPos = worldPos.xyz;
    WorldNormal = N;
    Tangent = T;
    TexCoords = aTexCoords * UVScale + UVOffset;
    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 460 core
#define USE_MATERIAL_UBO

#include "Common/Camera.glsl"
#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"
#include "Common/Parallax.glsl"
#include "Common/Dither.glsl"
#include "Common/NormalMapping.glsl"

uniform float u_VisibilityFade = 1.0;

in vec2 TexCoords;
in vec3 WorldPos;
in vec3 WorldNormal;
in vec3 Tangent;
in vec3 LocalPos;
in vec3 LocalNormal;
flat in int v_InstanceIdx;

layout(location = 0) out vec3 gNormal;
layout(location = 1) out float gRoughness;
layout(location = 2) out float gMetallic;
layout(location = 3) out uint gEntityID;
layout(location = 5) out float gSSS;

uniform uint u_EntityID;
uniform mat3 normalMatrix;

layout(binding = 0) uniform sampler2D albedoMap;
layout(binding = 1) uniform sampler2D roughnessMap;
layout(binding = 2) uniform sampler2D metallicMap;
layout(binding = 3) uniform sampler2D normalMap;
layout(binding = 6) uniform sampler2D subsurfScatterMap;

void main()
{
    float effVisFade = (v_InstanceIdx >= 0) ? u_Instances[v_InstanceIdx].visibilityFade : u_VisibilityFade;
    if (effVisFade < 1.0 && GetDitherThreshold(gl_FragCoord.xy) > effVisFade)
        discard;

    if (transparencyMode == 1)
        discard;

    vec3 N = normalize(WorldNormal);
    if (!gl_FrontFacing) N = -N;

    vec3 worldNmap;
    float roughnessOut;
    float metallicOut;
    float sssOut = 0.0;

    if (useTriplanar)
    {
        vec3 triPos = useWorldTriplanar ? WorldPos : LocalPos;
        vec3 triGeomNormal = useWorldTriplanar ? N : normalize(LocalNormal);
        vec3 triP = triPos * UVScale.x + vec3(UVOffset.x, UVOffset.y, 0.0);
        vec3 dPdx = dFdx(triP);
        vec3 dPdy = dFdy(triP);
        vec3 triWeights = GetTriplanarWeights(triGeomNormal, triplanarSharpness);

        if (transparencyMode == 2 || transparencyMode == 3)
        {
            float alpha = (useAlbedoMap ? SampleTriplanar(albedoMap, triP, triWeights, dPdx, dPdy).a : 1.0) * albedoColor.a;
            if (alpha < alphaCutoff)
                discard;
        }

        if (useNormalMap)
        {
            vec3 blendedNorm = SampleTriplanarNormal(normalMap, triP, triWeights, dPdx, dPdy, triGeomNormal, normalScale);
            mat3 effNormalMat = (v_InstanceIdx >= 0) ? mat3(u_Instances[v_InstanceIdx].normalMat4) : normalMatrix;
            worldNmap = useWorldTriplanar ? blendedNorm : normalize(effNormalMat * blendedNorm);
        }
        else
        {
            worldNmap = N;
        }

        roughnessOut = useRoughnessMap ? (SampleTriplanar(roughnessMap, triP, triWeights, dPdx, dPdy).r * roughnessValue) : roughnessValue;
        metallicOut = useMetallicMap ? SampleTriplanar(metallicMap, triP, triWeights, dPdx, dPdy).r : metallicValue;
        if (subsurfScatterEnabled)
        {
            float sssSample = useSubsurfScatterMap ? SampleTriplanar(subsurfScatterMap, triP, triWeights, dPdx, dPdy).r : 1.0;
            sssOut = sssSample * subsurfScatterStrength;
        }
    }
    else
    {
        vec2 ddx = vec2(0.0);
        vec2 ddy = vec2(0.0);
        vec2 mappedTexCoords = TexCoords;
        mat3 TBN;

        if (useNormalMap || useHeightMap)
        {
            TBN = BuildFragmentTBN(WorldPos, TexCoords, WorldNormal, Tangent, true);
            N = TBN[2];
        }

        if (useHeightMap)
        {
            ddx = dFdx(TexCoords);
            ddy = dFdy(TexCoords);
            float pomHitDepth = 0.0;
            vec3 viewDir = normalize(camPos - WorldPos);
            vec3 viewDirTS = transpose(TBN) * viewDir;
            mappedTexCoords = parallaxOcclusionMapping(TexCoords, viewDirTS, ddx, ddy, pomHitDepth);
        }

        if (transparencyMode == 2 || transparencyMode == 3)
        {
            float alpha = (useAlbedoMap ? (useHeightMap ? textureGrad(albedoMap, mappedTexCoords, ddx, ddy).a : texture(albedoMap, mappedTexCoords).a) : 1.0) * albedoColor.a;
            if (alpha < alphaCutoff)
                discard;
        }

        if (useNormalMap)
        {
            vec2 nRG = useHeightMap ? textureGrad(normalMap, mappedTexCoords, ddx, ddy).rg : texture(normalMap, mappedTexCoords).rg;
            worldNmap = normalize(TBN * UnpackNormalRG(nRG, normalScale));
        }
        else if (useHeightMap)
        {
            worldNmap = normalize(TBN * getNormalFromHeightMap(mappedTexCoords, ddx, ddy, heightScale));
        }
        else
        {
            worldNmap = N;
        }

        roughnessOut = useRoughnessMap
            ? ((useHeightMap ? textureGrad(roughnessMap, mappedTexCoords, ddx, ddy).r : texture(roughnessMap, mappedTexCoords).r) * roughnessValue)
            : roughnessValue;
        metallicOut = useMetallicMap
            ? (useHeightMap ? textureGrad(metallicMap, mappedTexCoords, ddx, ddy).r : texture(metallicMap, mappedTexCoords).r)
            : metallicValue;
        if (subsurfScatterEnabled)
        {
            float sssSample = useSubsurfScatterMap
                ? (useHeightMap ? textureGrad(subsurfScatterMap, mappedTexCoords, ddx, ddy).r : texture(subsurfScatterMap, mappedTexCoords).r)
                : 1.0;
            sssOut = sssSample * subsurfScatterStrength;
        }
    }

    gNormal = normalize(mat3(view) * worldNmap);
    gRoughness = clamp(roughnessOut, 0.04, 1.0);
    gMetallic = clamp(metallicOut, 0.0, 1.0);
    gEntityID = (v_InstanceIdx >= 0) ? u_Instances[v_InstanceIdx].entityId : u_EntityID;

    float sssVal = clamp(sssOut, 0.0, 1.0);
    if (!subsurfScatterEnabled || sssVal <= 0.001)
    {
        gSSS = 0.0;
    }
    else
    {
        gSSS = subsurfScatterSkinMode ? (0.5 + 0.5 * sssVal) : (0.5 * sssVal);
    }
}
