#shader compute
#version 460 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

struct GrassInstanceGPU
{
    vec4 posScaleY;        // xyz = worldPos, w = scaleY
    vec4 rotScaleXZFade;   // x = yaw, y = scaleXZ, z = fade, w = phase
    vec4 terrainNormalPad; // xyz = worldNormal, w = pad
};

layout(std430, binding = 3) buffer GrassIndirectBuffer
{
    uint count;
    uint instanceCount;
    uint firstIndex;
    int  baseVertex;
    uint baseInstance;
} b_Indirect;

layout(std430, binding = 4) writeonly buffer GrassInstanceBuffer
{
    GrassInstanceGPU b_Instances[];
};

layout(binding = 0) uniform sampler2D u_HeightMap;
layout(binding = 1) uniform sampler2D u_HoleMap;
layout(binding = 2) uniform sampler2DArray u_GrassDensityArray;

uniform mat4 u_TerrainModel;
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

uniform vec2 u_WidthRange;        // x = minWidth, y = maxWidth
uniform vec2 u_HeightRange;       // x = minHeight, y = maxHeight
uniform vec2 u_DistanceFade;      // x = maxDistance, y = fadeRange
uniform vec2 u_SlopeCosRange;     // x = minCos (maxSlope), y = maxCos (minSlope)
uniform vec2 u_JitterRotRandom;   // x = positionJitter, y = rotationRandomness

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
    vec2 texUV = (cUV * u_HeightMapTexel.y + 0.5) / u_HeightMapTexel.x;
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

    if (IsHole(uv))
        return;

    float density = textureLod(u_GrassDensityArray, vec3(uv, float(u_ProtoIndex)), 0.0).r;
    if (density <= 0.004 || rnd.z > density)
        return;

    float stepUV = 1.0 / max(1.0, u_HeightMapTexel.y);
    float hC = SampleNormHeight(uv) * u_TerrainDims.y;
    float hL = SampleNormHeight(uv - vec2(stepUV, 0.0)) * u_TerrainDims.y;
    float hR = SampleNormHeight(uv + vec2(stepUV, 0.0)) * u_TerrainDims.y;
    float hD = SampleNormHeight(uv - vec2(0.0, stepUV)) * u_TerrainDims.y;
    float hU = SampleNormHeight(uv + vec2(0.0, stepUV)) * u_TerrainDims.y;

    float dx = (2.0 * stepUV) * u_TerrainDims.x;
    float dz = (2.0 * stepUV) * u_TerrainDims.z;
    vec3 localN = normalize(vec3((hL - hR) / max(0.0001, dx), 1.0, (hD - hU) / max(0.0001, dz)));

    if (localN.y < u_SlopeCosRange.x || localN.y > u_SlopeCosRange.y + 0.001)
        return;

    vec3 localPos = vec3(jitteredLocalXZ.x, hC, jitteredLocalXZ.y);
    vec3 worldPos = (u_TerrainModel * vec4(localPos, 1.0)).xyz;

    float dist = distance(u_CameraPos, worldPos);
    if (dist > u_DistanceFade.x)
        return;

    vec3 rnd2 = Hash23(cellID + ivec2(31, 97), u_ProtoIndex + 53);
    float scaleXZ = mix(u_WidthRange.x, u_WidthRange.y, rnd2.x);
    float scaleY = mix(u_HeightRange.x, u_HeightRange.y, rnd2.y);
    float boundRadius = max(scaleXZ, scaleY) * 2.5 + 1.0;
    vec3 sphereCenter = worldPos + vec3(0.0, scaleY * 0.5, 0.0);

    for (int p = 0; p < 6; ++p)
    {
        if (dot(u_FrustumPlanes[p].xyz, sphereCenter) + u_FrustumPlanes[p].w < -boundRadius)
            return;
    }

    uint dstIdx = atomicAdd(b_Indirect.instanceCount, 1u);
    if (dstIdx >= u_MaxInstances)
    {
        atomicMin(b_Indirect.instanceCount, u_MaxInstances);
        return;
    }

    float fade = clamp((u_DistanceFade.x - dist) / max(0.01, u_DistanceFade.y), 0.0, 1.0);
    vec3 worldN = normalize(u_TerrainNormalMatrix * localN);
    float yaw = rnd2.z * 6.2831853 * u_JitterRotRandom.y;
    vec3 rnd3 = Hash23(cellID + ivec2(173, 419), u_ProtoIndex + 109);

    GrassInstanceGPU outInst;
    outInst.posScaleY = vec4(worldPos, scaleY);
    outInst.rotScaleXZFade = vec4(yaw, scaleXZ, fade, rnd3.y * 6.2831853);
    outInst.terrainNormalPad = vec4(worldN, rnd3.x);
    b_Instances[dstIdx] = outInst;
}
