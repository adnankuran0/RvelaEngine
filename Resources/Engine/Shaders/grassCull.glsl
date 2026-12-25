#shader compute
#version 460 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#define GRASS_BUFFER_WRITEONLY
#include "Common/Constants.glsl"
#include "Common/GrassCommon.glsl"

layout(std430, binding = 3) buffer GrassIndirectBuffer
{
    uint count;
    uint instanceCount;
    uint firstIndex;
    int  baseVertex;
    uint baseInstance;
} b_Indirect;

layout(binding = 0) uniform sampler2D u_HeightMap;
layout(binding = 1) uniform sampler2D u_HoleMap;
layout(binding = 2) uniform sampler2DArray u_GrassDensityArray;
layout(binding = 3) uniform sampler2D u_HiZTexture;

uniform mat4 u_TerrainModel;
uniform bool u_HasHoles;
uniform mat3 u_TerrainNormalMatrix;
uniform vec3 u_TerrainDims;       // x = worldWidth, y = maxHeight, z = worldLength
uniform vec2 u_HeightMapTexel;    // x = float(heightRes), y = float(heightRes - 1)

uniform ivec2 u_GridOriginCell;
uniform float u_CellStep;
uniform uint u_GridSide;
uniform uint u_MaxInstances;
uniform int u_ProtoIndex;

uniform vec3 u_CameraPos;
uniform vec4 u_FrustumPlanes[6];
uniform float u_PrefabRadius;

uniform vec2 u_WidthRange;        // x = minWidth, y = maxWidth
uniform vec2 u_HeightRange;       // x = minHeight, y = maxHeight
uniform vec2 u_DistanceFade;      // x = maxDistance, y = fadeRange
uniform vec2 u_SlopeCosRange;     // x = minCos (maxSlope), y = maxCos (minSlope)
uniform vec2 u_JitterRotRandom;   // x = positionJitter, y = rotationRandomness
uniform float u_YOffset;
uniform vec2 u_ClumpParams;
uniform bool u_UseHiZ;
uniform mat4 u_ViewProj;
uniform ivec2 u_HiZSize;
uniform int u_HiZMaxMip;
uniform bool u_AlignToNormal;
uniform vec3 u_MeshBounds;
uniform vec2 u_SwayMargin;

float Hash21(ivec2 p, int seed)
{
    uvec3 q = uvec3(uint(p.x), uint(p.y), uint(seed));
    q = q * 1664525u + 1013904223u;
    q.x += q.y * q.z;
    q.y += q.z * q.x;
    q.z += q.x * q.y;
    q ^= q >> 16u;
    q.x += q.y * q.z;
    return float(q.x & 0x00ffffffu) / float(0x01000000u);
}

float ValueNoise(vec2 p, int seed)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    ivec2 cell = ivec2(i);
    float a = Hash21(cell, seed);
    float b = Hash21(cell + ivec2(1, 0), seed);
    float c = Hash21(cell + ivec2(0, 1), seed);
    float d = Hash21(cell + ivec2(1, 1), seed);
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float MacroNoise(vec2 worldXZ, float scale, int seed)
{
    float n1 = ValueNoise(worldXZ / max(0.5, scale), seed);
    float n2 = ValueNoise(worldXZ / max(0.5, scale * 0.43) + vec2(37.1, 19.7), seed + 97);
    return n1 * 0.70 + n2 * 0.30;
}

bool IsHiZOccluded(vec3 bMin, vec3 bMax)
{
    vec2 uvMin = vec2(1e10);
    vec2 uvMax = vec2(-1e10);
    float minDepth = 1.0;

    for (int i = 0; i < 8; ++i)
    {
        vec3 corner = vec3(
            (i & 1) != 0 ? bMax.x : bMin.x,
            (i & 2) != 0 ? bMax.y : bMin.y,
            (i & 4) != 0 ? bMax.z : bMin.z
        );
        vec4 clip = u_ViewProj * vec4(corner, 1.0);
        if (clip.w <= 0.0001 || clip.z < -clip.w)
            return false;

        vec3 ndc = clip.xyz / clip.w;
        vec2 uv = ndc.xy * 0.5 + 0.5;
        float depth = ndc.z * 0.5 + 0.5;
        uvMin = min(uvMin, uv);
        uvMax = max(uvMax, uv);
        minDepth = min(minDepth, depth);
    }

    if (uvMax.x < 0.0 || uvMin.x > 1.0 || uvMax.y < 0.0 || uvMin.y > 1.0)
        return true;

    uvMin = clamp(uvMin, vec2(0.0), vec2(1.0));
    uvMax = clamp(uvMax, vec2(0.0), vec2(1.0));
    vec2 rectTexels = (uvMax - uvMin) * vec2(u_HiZSize);
    float mip = clamp(ceil(log2(max(max(rectTexels.x, rectTexels.y), 1.0))), 0.0, float(u_HiZMaxMip));

    float d00 = textureLod(u_HiZTexture, vec2(uvMin.x, uvMin.y), mip).r;
    float d10 = textureLod(u_HiZTexture, vec2(uvMax.x, uvMin.y), mip).r;
    float d01 = textureLod(u_HiZTexture, vec2(uvMin.x, uvMax.y), mip).r;
    float d11 = textureLod(u_HiZTexture, vec2(uvMax.x, uvMax.y), mip).r;
    float maxOccluderDepth = max(max(d00, d10), max(d01, d11));

    return minDepth > maxOccluderDepth;
}

vec3 Hash23(ivec2 p, int seed)
{
    uvec3 q = uvec3(uint(p.x), uint(p.y), uint(seed));
    q = q * 1664525u + 1013904223u;
    q.x += q.y * q.z;
    q.y += q.z * q.x;
    q.z += q.x * q.y;
    q ^= q >> 16u;
    q.x += q.y * q.z;
    q.y += q.z * q.x;
    q.z += q.x * q.y;
    return vec3(q & uvec3(0x00ffffffu)) / float(0x01000000u);
}

float SampleNormHeight(vec2 uv)
{
    vec2 cUV = clamp(uv, 0.0, 1.0);
    vec2 texUV = (cUV * u_HeightMapTexel.y + 0.5) / max(1.0, u_HeightMapTexel.x);
    return textureLod(u_HeightMap, texUV, 0.0).r;
}

bool IsHole(vec2 uv)
{
    float quads = max(1.0, u_HeightMapTexel.y);
    vec2 hUV = clamp(uv, vec2(0.5 / quads), vec2((quads - 0.5) / quads));
    return textureLod(u_HoleMap, hUV, 0.0).r > 0.5;
}

void main()
{
    uvec2 gid = gl_GlobalInvocationID.xy;
    if (gid.x >= u_GridSide || gid.y >= u_GridSide)
        return;

    ivec2 cellID = u_GridOriginCell + ivec2(gid);
    vec3 rnd = Hash23(cellID, u_ProtoIndex + 17);

    vec2 jitteredLocalXZ = (vec2(cellID) + (rnd.xy - 0.5) * u_JitterRotRandom.x) * u_CellStep;
    vec2 uv = (jitteredLocalXZ / u_TerrainDims.xz) + 0.5;

    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
        return;

    float density = textureLod(u_GrassDensityArray, vec3(uv, float(u_ProtoIndex)), 0.0).r;
    if (density <= 0.004)
        return;
    if (u_HasHoles && IsHole(uv))
        return;

    float hC = SampleNormHeight(uv) * u_TerrainDims.y;
    vec3 localPos = vec3(jitteredLocalXZ.x, hC + u_YOffset, jitteredLocalXZ.y);
    vec3 worldPos = (u_TerrainModel * vec4(localPos, 1.0)).xyz;

    vec3 delta = u_CameraPos - worldPos;
    float distSq = dot(delta, delta);
    if (distSq > u_DistanceFade.x * u_DistanceFade.x)
        return;

    float maxTotalH = max(0.1, (u_MeshBounds.z - min(0.0, u_MeshBounds.y)) * u_HeightRange.y);
    float maxBoundRadius = max(max(u_MeshBounds.x * u_WidthRange.y, 0.25), maxTotalH * (1.0 + u_SwayMargin.x + u_SwayMargin.y))
        + max(2.0, u_PrefabRadius + 0.5);
    vec3 sphereCenter = worldPos + vec3(0.0, maxTotalH * 0.5, 0.0);

    for (int p = 0; p < 6; ++p)
    {
        if (dot(u_FrustumPlanes[p].xyz, sphereCenter) + u_FrustumPlanes[p].w < -maxBoundRadius)
            return;
    }

    float macro = 0.5;
    if (u_ClumpParams.x > 0.001)
        macro = MacroNoise(worldPos.xz, u_ClumpParams.y, u_ProtoIndex * 13 + 7);

    float effectiveDensity = clamp(density * mix(1.0, smoothstep(0.15, 0.85, macro) * 1.45, u_ClumpParams.x * 0.75), 0.0, 1.0);
    if (rnd.z > effectiveDensity)
        return;

    float dist = sqrt(distSq);

    vec3 rnd2 = Hash23(cellID + ivec2(31, 97), u_ProtoIndex + 53);
    float widthT = mix(rnd2.x, clamp(macro * 0.65 + rnd2.x * 0.35, 0.0, 1.0), u_ClumpParams.x);
    float heightT = mix(rnd2.y, clamp(macro * 0.75 + rnd2.y * 0.25, 0.0, 1.0), u_ClumpParams.x);
    float scaleXZ = mix(u_WidthRange.x, u_WidthRange.y, widthT);
    float scaleY = mix(u_HeightRange.x, u_HeightRange.y, heightT);
    float totalH = max(0.1, (u_MeshBounds.z - min(0.0, u_MeshBounds.y)) * scaleY);

    float stepUV = 1.0 / max(1.0, u_HeightMapTexel.y);
    float hL = SampleNormHeight(uv - vec2(stepUV, 0.0)) * u_TerrainDims.y;
    float hR = SampleNormHeight(uv + vec2(stepUV, 0.0)) * u_TerrainDims.y;
    float hD = SampleNormHeight(uv - vec2(0.0, stepUV)) * u_TerrainDims.y;
    float hU = SampleNormHeight(uv + vec2(0.0, stepUV)) * u_TerrainDims.y;

    float dx = max(0.0001, (2.0 * stepUV) * u_TerrainDims.x);
    float dz = max(0.0001, (2.0 * stepUV) * u_TerrainDims.z);
    vec3 localN = normalize(vec3((hL - hR) / dx, 1.0, (hD - hU) / dz));

    if (localN.y < u_SlopeCosRange.x || localN.y > u_SlopeCosRange.y + 0.001)
        return;

    vec3 worldN = normalize(u_TerrainNormalMatrix * localN);
    if (u_UseHiZ)
    {
        float slopeSin = sqrt(max(0.0, 1.0 - worldN.y * worldN.y));
        float rxz = max(u_MeshBounds.x * scaleXZ, 0.25)
            + totalH * (u_SwayMargin.x + u_SwayMargin.y)
            + (u_AlignToNormal ? slopeSin * totalH : 0.0)
            + 0.15;
        float minY = worldPos.y + min(0.0, u_MeshBounds.y * scaleY) - 0.15;
        float maxY = worldPos.y + max(0.1, u_MeshBounds.z * scaleY) + 0.25;
        if (IsHiZOccluded(vec3(worldPos.x - rxz, minY, worldPos.z - rxz), vec3(worldPos.x + rxz, maxY, worldPos.z + rxz)))
            return;
    }

    uint dstIdx = atomicAdd(b_Indirect.instanceCount, 1u);
    if (dstIdx >= u_MaxInstances)
    {
        atomicMin(b_Indirect.instanceCount, u_MaxInstances);
        return;
    }

    float fade = clamp((u_DistanceFade.x - dist) / max(0.01, u_DistanceFade.y), 0.0, 1.0);
    float yaw = rnd2.z * TWO_PI * u_JitterRotRandom.y;
    vec3 rnd3 = Hash23(cellID + ivec2(173, 419), u_ProtoIndex + 109);
    float colorVar = mix(rnd3.x, clamp((1.0 - macro) * 0.75 + rnd3.x * 0.25, 0.0, 1.0), u_ClumpParams.x);

    GrassInstanceGPU outInst;
    outInst.posScaleY = vec4(worldPos, scaleY);
    outInst.rotScaleXZFade = vec4(yaw, scaleXZ, fade, rnd3.y * TWO_PI);
    outInst.terrainNormalPad = vec4(worldN, colorVar);
    b_Instances[dstIdx] = outInst;
}
