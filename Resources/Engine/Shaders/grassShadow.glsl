#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aTexCoords;

struct GrassInstanceGPU
{
    vec4 posScaleY;
    vec4 rotScaleXZFade;
    vec4 terrainNormalPad;
};

layout(std430, binding = 4) readonly buffer GrassInstanceBuffer
{
    GrassInstanceGPU b_Instances[];
};

uniform mat4 lightSpaceMatrix;
uniform float u_Time;
uniform vec2 u_WindDir;
uniform float u_WindStrength;
uniform float u_WindSpeed;
uniform bool u_AlignToNormal;
uniform float u_MeshHeight;
uniform float u_TiltRandomness;

out vec2 v_UV;
out float v_Fade;

void main()
{
    GrassInstanceGPU inst = b_Instances[gl_InstanceID];
    vec3 basePos = inst.posScaleY.xyz;
    float scaleY = inst.posScaleY.w;
    float yaw = inst.rotScaleXZFade.x;
    float scaleXZ = inst.rotScaleXZFade.y;
    v_Fade = inst.rotScaleXZFade.z;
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
    if (u_AlignToNormal)
    {
        vec3 up = terrainN;
        vec3 refAxis = abs(up.z) < 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec3 right = normalize(cross(refAxis, up));
        vec3 fwd = cross(up, right);
        alignMat = mat3(right, up, fwd);
    }

    vec3 scaledLocal = vec3(aPos.x * scaleXZ, aPos.y * scaleY, aPos.z * scaleXZ);
    float hFactor = clamp(aPos.y / max(0.05, u_MeshHeight), 0.0, 1.0);
    float bendWeight = hFactor * hFactor;

    vec2 tiltXZ = vec2(sin(phase * 1.73), cos(phase * 2.19)) * (u_TiltRandomness * 0.55 * hFactor * scaleY);
    vec3 worldOffset = alignMat * (rotY * scaledLocal + vec3(tiltXZ.x, -length(tiltXZ) * 0.22 * hFactor, tiltXZ.y));
    float wave = sin(u_Time * u_WindSpeed + dot(basePos.xz, u_WindDir) * 0.45 + phase)
               + 0.45 * sin(u_Time * u_WindSpeed * 2.1 + basePos.x * 1.1 - phase);
    vec2 windDisp = u_WindDir * (wave * u_WindStrength * bendWeight * scaleY);
    worldOffset.xz += windDisp;
    worldOffset.y -= length(windDisp) * 0.25 * bendWeight;

    v_UV = aTexCoords;
    gl_Position = lightSpaceMatrix * vec4(basePos + worldOffset, 1.0);
}

#shader fragment
#version 460 core

#include "Common/Dither.glsl"

in vec2 v_UV;
in float v_Fade;

layout(binding = 0) uniform sampler2D u_GrassAlbedo;
uniform bool u_UseAlbedoMap;
uniform float u_AlphaCutoff;

void main()
{
    if (v_Fade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_Fade)
        discard;

    if (u_UseAlbedoMap && texture(u_GrassAlbedo, v_UV).a < u_AlphaCutoff)
        discard;
}
