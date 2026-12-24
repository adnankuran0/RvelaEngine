#ifndef RV_TERRAIN_SURFACE_GLSL
#define RV_TERRAIN_SURFACE_GLSL

#include "TerrainCommon.glsl"

struct TerrainSurfaceSample
{
    vec3 albedo;
    vec3 worldNormal;
    float roughness;
    float metallic;
    float ao;
};

vec3 TerrainUnpackNormal(vec2 rg, float scale)
{
    vec2 xy = (rg * 2.0 - 1.0) * scale;
    float z = sqrt(max(0.0, 1.0 - dot(xy, xy)));
    return normalize(vec3(xy, z));
}

vec4 SampleArrayAntiTiled(sampler2DArray texArr, float layerIdx, vec2 baseUV, vec2 ddx, vec2 ddy, float macroBlend)
{
    vec4 nearS = textureGrad(texArr, vec3(baseUV, layerIdx), ddx, ddy);
    if (macroBlend <= 0.03)
        return nearS;

    vec2 farUV = baseUV * 0.23 + vec2(0.37, 0.71);
    vec4 farS = textureGrad(texArr, vec3(farUV, layerIdx), ddx * 0.23, ddy * 0.23);
    return mix(nearS, farS, macroBlend);
}

vec2 SampleNormalArrayAntiTiled(float layerIdx, vec2 baseUV, vec2 ddx, vec2 ddy, float macroBlend)
{
    vec2 nearN = textureGrad(u_NormalArray, vec3(baseUV, layerIdx), ddx, ddy).rg;
    if (macroBlend <= 0.03)
        return nearN;

    vec2 farUV = baseUV * 0.23 + vec2(0.37, 0.71);
    vec2 farN = textureGrad(u_NormalArray, vec3(farUV, layerIdx), ddx * 0.23, ddy * 0.23).rg;
    return mix(nearN, farN, macroBlend * 0.65);
}

TerrainSurfaceSample EvaluateTerrainLayersGrad(
    vec2 terrainUV,
    vec3 worldPos,
    vec3 geomN,
    vec3 geomT,
    vec3 geomB,
    float distToCam,
    bool skipNormalAndARM,
    vec3 dPosX, vec3 dPosY,
    vec2 uvDx, vec2 uvDy)
{
    vec4 s0 = textureGrad(u_SplatMap0, terrainUV, uvDx, uvDy);
    vec4 s1 = vec4(0.0);
    if (u_LayerBlend[4].w > 0.0 || u_LayerBlend[5].w > 0.0 ||
        u_LayerBlend[6].w > 0.0 || u_LayerBlend[7].w > 0.0)
        s1 = textureGrad(u_SplatMap1, terrainUV, uvDx, uvDy);

    float rawW[8];
    rawW[0] = s0.r * u_LayerBlend[0].w;
    rawW[1] = s0.g * u_LayerBlend[1].w;
    rawW[2] = s0.b * u_LayerBlend[2].w;
    rawW[3] = s0.a * u_LayerBlend[3].w;
    rawW[4] = s1.r * u_LayerBlend[4].w;
    rawW[5] = s1.g * u_LayerBlend[5].w;
    rawW[6] = s1.b * u_LayerBlend[6].w;
    rawW[7] = s1.a * u_LayerBlend[7].w;

    float sumRaw = 0.0;
    for (int i = 0; i < 8; ++i) sumRaw += rawW[i];
    if (sumRaw < 0.0001)
    {
        rawW[0] = 1.0;
        sumRaw = 1.0;
    }
    for (int i = 0; i < 8; ++i) rawW[i] /= sumRaw;

    float slopeDeg = degrees(acos(clamp(abs(geomN.y), 0.0, 1.0)));
    float autoW[8];
    float autoSum = 0.0;
    for (int i = 0; i < 8; ++i)
    {
        if (u_LayerBlend[i].w > 0.5 && u_LayerAutoSlope[i].x > 0.5)
        {
            float minS = u_LayerAutoSlope[i].y;
            float maxS = u_LayerAutoSlope[i].z;
            float blendS = max(0.5, u_LayerAutoSlope[i].w);
            float lowerW = (minS <= 0.5) ? 1.0 : smoothstep(minS - blendS, minS + blendS, slopeDeg);
            float upperW = (maxS >= 89.5) ? 1.0 : (1.0 - smoothstep(maxS - blendS, maxS + blendS, slopeDeg));
            autoW[i] = clamp(lowerW * upperW, 0.0, 1.0);
            autoSum += autoW[i];
        }
        else
        {
            autoW[i] = 0.0;
        }
    }

    if (autoSum > 0.0001)
    {
        float autoCov = min(1.0, autoSum);
        float baseRemain = 1.0 - autoCov;
        float invAuto = (autoSum > 1.0) ? (1.0 / autoSum) : 1.0;
        float reSum = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            if (u_LayerAutoSlope[i].x > 0.5)
                rawW[i] = max(rawW[i] * baseRemain, autoW[i] * invAuto);
            else
                rawW[i] *= baseRemain;
            reSum += rawW[i];
        }
        if (reSum > 0.0001)
        {
            float invReSum = 1.0 / reSum;
            for (int i = 0; i < 8; ++i) rawW[i] *= invReSum;
        }
    }

    float macroBlend = smoothstep(18.0, 85.0, distToCam) * u_AntiTilingStrength;
    float slopeFactor = 1.0 - abs(geomN.y);
    float cliffMask = smoothstep(max(0.05, u_TriplanarSlopeThreshold - 0.15), min(0.98, u_TriplanarSlopeThreshold + 0.15), slopeFactor);

    mat3 TBN = mat3(geomT, geomB, geomN);

    vec4 sampledAlbedoH[8];
    vec3 sampledWorldN[8];
    vec3 sampledARM[8];
    float modHeight[8];
    float avgContrast = 0.0;
    float maxH = -10.0;

    vec3 nSign = vec3(geomN.x >= 0.0 ? 1.0 : -1.0,
                      geomN.y >= 0.0 ? 1.0 : -1.0,
                      geomN.z >= 0.0 ? 1.0 : -1.0);

    for (int i = 0; i < 8; ++i)
    {
        if (rawW[i] <= 0.02)
        {
            sampledAlbedoH[i] = vec4(0.0);
            sampledWorldN[i] = geomN;
            sampledARM[i] = vec3(1.0, 0.85, 0.0);
            modHeight[i] = -10.0;
            continue;
        }

        float fLayer = float(i);
        vec2 tileScale = u_LayerTile[i].xy;
        vec2 tileOffset = u_LayerTile[i].zw;
        float normalScale = u_LayerPBR[i].w;
        bool hasNormalTex = !skipNormalAndARM && (u_LayerTexFlags[i].y > 0.5) && (normalScale > 0.001);
        bool hasARMTex = !skipNormalAndARM && (u_LayerTexFlags[i].z > 0.5);
#ifdef TERRAIN_GBUFFER_ONLY
        bool needAlbedoH = (u_LayerBlend[i].x > 0.01) && (u_LayerTexFlags[i].w > 0.5);
#else
        bool needAlbedoH = (u_LayerTexFlags[i].x > 0.5) || (u_LayerTexFlags[i].w > 0.5);
#endif
        bool allowTriplanar = (u_LayerBlend[i].y > 0.5) && (cliffMask > 0.02) && (distToCam < 180.0) && (needAlbedoH || hasNormalTex || hasARMTex);

        vec2 uvY = worldPos.xz * tileScale + tileOffset;
        vec2 ddxY = dPosX.xz * tileScale;
        vec2 ddyY = dPosY.xz * tileScale;

        if (!allowTriplanar)
        {
            vec4 albH = needAlbedoH ? SampleArrayAntiTiled(u_AlbedoHeightArray, fLayer, uvY, ddxY, ddyY, macroBlend) : vec4(1.0, 1.0, 1.0, 0.5);
            vec3 arm = hasARMTex ? SampleArrayAntiTiled(u_ARMArray, fLayer, uvY, ddxY, ddyY, macroBlend).rgb : vec3(1.0);

            sampledAlbedoH[i] = vec4(albH.rgb * u_LayerTint[i].rgb, albH.a);
            if (hasNormalTex)
            {
                vec2 nRG = SampleNormalArrayAntiTiled(fLayer, uvY, ddxY, ddyY, macroBlend);
                sampledWorldN[i] = normalize(TBN * TerrainUnpackNormal(nRG, normalScale));
            }
            else
            {
                sampledWorldN[i] = geomN;
            }
            sampledARM[i] = vec3(arm.r * u_LayerPBR[i].z, arm.g * u_LayerPBR[i].x, arm.b * u_LayerPBR[i].y);
        }
        else
        {
            float sharpness = max(1.0, u_LayerBlend[i].z);
            vec3 triW = pow(max(abs(geomN), vec3(1e-5)), vec3(sharpness));
            triW /= max(0.00001, triW.x + triW.y + triW.z);
            triW = mix(vec3(0.0, 1.0, 0.0), triW, cliffMask);

            // Prune negligible triplanar axes (< 5%) and renormalize to avoid redundant texture taps
            vec3 activeAxis = step(vec3(0.05), triW);
            triW *= activeAxis;
            float triWSum = triW.x + triW.y + triW.z;
            if (triWSum > 0.0001)
                triW /= triWSum;
            else
                triW = vec3(0.0, 1.0, 0.0);

            vec4 albH = needAlbedoH ? vec4(0.0) : vec4(1.0, 1.0, 1.0, 0.5);
            vec3 arm = hasARMTex ? vec3(0.0) : vec3(1.0);
            vec3 triNorm = hasNormalTex ? vec3(0.0) : geomN;

            if (triW.y > 0.04)
            {
                if (needAlbedoH) albH += SampleArrayAntiTiled(u_AlbedoHeightArray, fLayer, uvY, ddxY, ddyY, macroBlend) * triW.y;
                if (hasARMTex)   arm  += SampleArrayAntiTiled(u_ARMArray, fLayer, uvY, ddxY, ddyY, macroBlend).rgb * triW.y;
                if (hasNormalTex)
                {
                    vec2 rY = SampleNormalArrayAntiTiled(fLayer, uvY, ddxY, ddyY, macroBlend);
                    vec3 nY = TerrainUnpackNormal(rY, normalScale);
                    vec3 tNormY = vec3(nY.x + geomN.x, abs(nY.z) * geomN.y, -nY.y + geomN.z);
                    triNorm += tNormY * triW.y;
                }
            }
            if (triW.x > 0.04)
            {
                vec2 uvX = worldPos.zy * vec2(-1.0, 1.0) * tileScale + tileOffset;
                vec2 ddxX = dPosX.zy * vec2(-1.0, 1.0) * tileScale;
                vec2 ddyX = dPosY.zy * vec2(-1.0, 1.0) * tileScale;
                if (needAlbedoH) albH += SampleArrayAntiTiled(u_AlbedoHeightArray, fLayer, uvX, ddxX, ddyX, macroBlend) * triW.x;
                if (hasARMTex)   arm  += SampleArrayAntiTiled(u_ARMArray, fLayer, uvX, ddxX, ddyX, macroBlend).rgb * triW.x;
                if (hasNormalTex)
                {
                    vec2 rX = SampleNormalArrayAntiTiled(fLayer, uvX, ddxX, ddyX, macroBlend);
                    vec3 nX = TerrainUnpackNormal(rX, normalScale);
                    vec3 tNormX = vec3(abs(nX.z) * geomN.x, nX.y + geomN.y, -nX.x * nSign.x + geomN.z);
                    triNorm += tNormX * triW.x;
                }
            }
            if (triW.z > 0.04)
            {
                vec2 uvZ = worldPos.xy * tileScale + tileOffset;
                vec2 ddxZ = dPosX.xy * tileScale;
                vec2 ddyZ = dPosY.xy * tileScale;
                if (needAlbedoH) albH += SampleArrayAntiTiled(u_AlbedoHeightArray, fLayer, uvZ, ddxZ, ddyZ, macroBlend) * triW.z;
                if (hasARMTex)   arm  += SampleArrayAntiTiled(u_ARMArray, fLayer, uvZ, ddxZ, ddyZ, macroBlend).rgb * triW.z;
                if (hasNormalTex)
                {
                    vec2 rZ = SampleNormalArrayAntiTiled(fLayer, uvZ, ddxZ, ddyZ, macroBlend);
                    vec3 nZ = TerrainUnpackNormal(rZ, normalScale);
                    vec3 tNormZ = vec3(nZ.x * nSign.z + geomN.x, nZ.y + geomN.y, abs(nZ.z) * geomN.z);
                    triNorm += tNormZ * triW.z;
                }
            }

            sampledAlbedoH[i] = vec4(albH.rgb * u_LayerTint[i].rgb, albH.a);
            float triLen = length(triNorm);
            sampledWorldN[i] = (hasNormalTex && triLen > 1e-5) ? (triNorm / triLen) : geomN;
            sampledARM[i] = vec3(arm.r * u_LayerPBR[i].z, arm.g * u_LayerPBR[i].x, arm.b * u_LayerPBR[i].y);
        }

        float hbStrength = clamp(u_LayerBlend[i].x, 0.0, 1.0);
        modHeight[i] = mix(0.5, sampledAlbedoH[i].a, hbStrength) + rawW[i];
        maxH = max(maxH, modHeight[i]);
        avgContrast += hbStrength * rawW[i];
    }

    float transitionDepth = mix(0.55, 0.10, clamp(avgContrast, 0.0, 1.0));
    maxH -= transitionDepth;

    float finalW[8];
    float sumFinal = 0.0;
    for (int i = 0; i < 8; ++i)
    {
        finalW[i] = (rawW[i] > 0.02) ? max(modHeight[i] - maxH, 0.0) * rawW[i] : 0.0;
        sumFinal += finalW[i];
    }

    TerrainSurfaceSample surf;
    surf.albedo = vec3(0.0);
    surf.worldNormal = vec3(0.0);
    surf.roughness = 0.0;
    surf.metallic = 0.0;
    surf.ao = 0.0;

    if (sumFinal <= 0.00001)
    {
        for (int i = 0; i < 8; ++i) finalW[i] = rawW[i];
        sumFinal = 1.0;
    }

    for (int i = 0; i < 8; ++i)
    {
        float w = finalW[i] / sumFinal;
        if (w <= 0.0001) continue;
        surf.albedo += sampledAlbedoH[i].rgb * w;
        surf.worldNormal += sampledWorldN[i] * w;
        surf.ao += sampledARM[i].x * w;
        surf.roughness += sampledARM[i].y * w;
        surf.metallic += sampledARM[i].z * w;
    }

    float nLen = length(surf.worldNormal);
    surf.worldNormal = (nLen > 1e-5) ? (surf.worldNormal / nLen) : geomN;
    surf.roughness = clamp(surf.roughness, 0.04, 1.0);
    surf.metallic = clamp(surf.metallic, 0.0, 1.0);
    surf.ao = clamp(surf.ao, 0.0, 1.0);
    return surf;
}

#ifndef RV_SURFACE_BAKE
TerrainSurfaceSample EvaluateTerrainLayers(
    vec2 terrainUV, vec3 worldPos, vec3 geomN, vec3 geomT, vec3 geomB,
    float distToCam, bool skipNormalAndARM)
{
    return EvaluateTerrainLayersGrad(terrainUV, worldPos, geomN, geomT, geomB, distToCam,
        skipNormalAndARM, dFdx(worldPos), dFdy(worldPos), dFdx(terrainUV), dFdy(terrainUV));
}

TerrainSurfaceSample EvaluateTerrainLayers(
    vec2 terrainUV,
    vec3 worldPos,
    vec3 geomN,
    vec3 geomT,
    vec3 geomB,
    float distToCam)
{
    return EvaluateTerrainLayers(terrainUV, worldPos, geomN, geomT, geomB, distToCam, false);
}
#endif

#endif
