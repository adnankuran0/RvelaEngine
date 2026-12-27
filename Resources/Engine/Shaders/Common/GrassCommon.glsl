#ifndef GRASS_COMMON_GLSL
#define GRASS_COMMON_GLSL

struct GrassInstanceGPU
{
    vec4 posScaleY;        // xyz = worldPos, w = scaleY
    vec4 rotScaleXZFade;   // x = yaw, y = scaleXZ, z = fade, w = phase
    vec4 terrainNormalPad; // xyz = worldNormal, w = colorVar
};

#ifdef GRASS_BUFFER_WRITEONLY
layout(std430, binding = 4) writeonly buffer GrassInstanceBuffer
{
    GrassInstanceGPU b_Instances[];
};
#else
layout(std430, binding = 4) readonly buffer GrassInstanceBuffer
{
    GrassInstanceGPU b_Instances[];
};
#endif

#ifndef GRASS_BUFFER_WRITEONLY
#include "Common/FoliageBend.glsl"

uniform mat4 u_GrassPartTransform;
uniform mat3 u_GrassPartNormal;
uniform vec2 u_GrassUVScale;
uniform vec2 u_GrassUVOffset;
uniform float u_BendStrength;

struct GrassVertexResult
{
    vec3 worldPos;
    vec3 worldNormal;
    float fade;
    float heightGrad;
    float colorVar;
};

GrassVertexResult EvaluateGrassVertex(
    GrassInstanceGPU inst,
    vec3 aPos,
    vec3 aNormal,
    bool alignToNormal,
    float meshHeight,
    float tiltRandomness,
    float time,
    vec2 windDir,
    float windStrength,
    float windSpeed)
{
    aPos = (u_GrassPartTransform * vec4(aPos, 1.0)).xyz;
    aNormal = u_GrassPartNormal * aNormal;
    vec3 basePos = inst.posScaleY.xyz;
    float scaleY = inst.posScaleY.w;
    float yaw = inst.rotScaleXZFade.x;
    float scaleXZ = inst.rotScaleXZFade.y;
    float fade = inst.rotScaleXZFade.z;
    float phase = inst.rotScaleXZFade.w;
    vec3 terrainN = normalize(inst.terrainNormalPad.xyz);

    float cy = cos(yaw);
    float sy = sin(yaw);
    mat3 rotY = mat3(
        vec3( cy, 0.0, sy),
        vec3(0.0, 1.0, 0.0),
        vec3(-sy, 0.0, cy)
    );

    mat3 alignMat = mat3(1.0);
    if (alignToNormal)
    {
        vec3 up = terrainN;
        vec3 refAxis = abs(up.z) < 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec3 right = normalize(cross(refAxis, up));
        vec3 fwd = cross(up, right);
        alignMat = mat3(right, up, fwd);
    }

    vec3 scaledLocal = vec3(aPos.x * scaleXZ, aPos.y * scaleY, aPos.z * scaleXZ);
    float hFactor = clamp(aPos.y / max(0.05, meshHeight), 0.0, 1.0);
    float bendWeight = hFactor * hFactor;

    vec2 tiltXZ = vec2(sin(phase * 1.73), cos(phase * 2.19)) * (tiltRandomness * 0.55 * hFactor * scaleY);
    vec3 worldOffset = alignMat * (rotY * scaledLocal + vec3(tiltXZ.x, -length(tiltXZ) * 0.22 * hFactor, tiltXZ.y));

    vec2 bendVec = EvaluateFoliageBend(basePos, max(0.05, meshHeight) * scaleY, u_BendStrength);
    float bendMag = length(bendVec);
    float windAtten = 1.0 - 0.70 * bendMag;

    float wave = sin(time * windSpeed + dot(basePos.xz, windDir) * 0.45 + phase)
               + 0.45 * sin(time * windSpeed * 2.1 + basePos.x * 1.1 - phase);
    float windScalar = wave * windStrength * windAtten * bendWeight * scaleY;
    vec2 windDisp = windDir * windScalar;
    worldOffset.xz += windDisp;
    worldOffset.y -= abs(windScalar) * length(windDir) * 0.25 * bendWeight;

    vec3 bladeNormal = normalize(alignMat * (rotY * aNormal));

    vec2 bendDir = vec2(0.0);
    if (bendMag > 0.0001)
    {
        bendDir = bendVec / bendMag;
        float stemWeight = hFactor * (0.35 + 0.65 * hFactor);
        float bendAngle = bendMag * 1.32 * stemWeight;
        float cb = cos(bendAngle);
        float sb = sin(bendAngle);

        float projU = dot(worldOffset.xz, bendDir);
        float projY = worldOffset.y;
        vec3 perp = worldOffset - vec3(bendDir.x * projU, projY, bendDir.y * projU);
        worldOffset = perp + vec3(bendDir.x * (projU * cb + projY * sb), -projU * sb + projY * cb, bendDir.y * (projU * cb + projY * sb));

        float nProjU = dot(bladeNormal.xz, bendDir);
        float nProjY = bladeNormal.y;
        vec3 nPerp = bladeNormal - vec3(bendDir.x * nProjU, nProjY, bendDir.y * nProjU);
        bladeNormal = normalize(nPerp + vec3(bendDir.x * (nProjU * cb + nProjY * sb), -nProjU * sb + nProjY * cb, bendDir.y * (nProjU * cb + nProjY * sb)));
    }

    vec3 bentBaseNormal = mix(terrainN, vec3(0.0, 1.0, 0.0), 0.20) + bladeNormal * 0.12;
    if (bendMag > 0.0001)
        bentBaseNormal += vec3(bendDir.x, 0.0, bendDir.y) * (bendMag * 0.25 * hFactor);

    GrassVertexResult res;
    res.worldPos = basePos + worldOffset;
    res.worldNormal = normalize(bentBaseNormal);
    res.fade = fade;
    res.heightGrad = hFactor;
    res.colorVar = inst.terrainNormalPad.w;
    return res;
}
#endif

#endif
