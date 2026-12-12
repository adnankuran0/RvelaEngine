#ifndef DEPTH_GLSL
#define DEPTH_GLSL

vec3 ReconstructViewPos(vec2 uv, float depth, mat4 invProj)
{
    vec4 ndc = vec4(
        uv.x * 2.0 - 1.0,
        uv.y * 2.0 - 1.0,
        depth * 2.0 - 1.0,
        1.0
    );
    vec4 viewPos = invProj * ndc;
    return viewPos.xyz / viewPos.w;
}

float ReconstructViewZ(float depth, mat4 invProj)
{
    float ndcZ = depth * 2.0 - 1.0;
    float w = ndcZ * invProj[2][3] + invProj[3][3];
    return (ndcZ * invProj[2][2] + invProj[3][2]) / w;
}

float LinearizeDepth(float depth, float nearP, float farP)
{
    float z = depth * 2.0 - 1.0;
    return (2.0 * nearP * farP) / max(farP + nearP - z * (farP - nearP), 1e-5);
}

float LinearizeDepth01(float depth, float nearP, float farP)
{
    return clamp((LinearizeDepth(depth, nearP, farP) - nearP) / max(farP - nearP, 1e-5), 0.0, 1.0);
}

bool ProjectViewToUV(vec3 viewPos, mat4 proj, out vec2 uv, out float ndcZ)
{
    vec4 clip = proj * vec4(viewPos, 1.0);
    if (clip.w <= 0.0)
    {
        uv = vec2(0.0);
        ndcZ = 0.0;
        return false;
    }
    vec3 ndc = clip.xyz / clip.w;
    uv = ndc.xy * 0.5 + 0.5;
    ndcZ = ndc.z;
    return uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0;
}

float ScreenEdgeFade(vec2 uv, float border)
{
    vec2 edge = min(uv, 1.0 - uv);
    return smoothstep(0.0, border, min(edge.x, edge.y));
}

#endif