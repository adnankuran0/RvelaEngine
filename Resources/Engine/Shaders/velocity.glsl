#shader vertex
#version 460 core

#include "Common/FullscreenQuad.glsl"

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main()
{
    OutputFullscreenQuad(aPos, aTexCoords, TexCoords);
}

#shader fragment
#version 460 core

#include "Common/Depth.glsl"

in vec2 TexCoords;
layout(location = 0) out vec4 outVelocity;
layout(location = 1) out float outLinearDepth;
layout(location = 2) out uint outEntity;

layout(binding = 0) uniform sampler2D u_DepthTexture;
layout(binding = 1) uniform usampler2D u_Entity;
layout(binding = 2) uniform usampler2D u_PreviousEntity;
layout(binding = 3) uniform sampler2D u_PreviousDepth;

struct Motion { mat4 reprojection; uvec4 entity; };
layout(std430, binding = 5) readonly buffer ObjectMotion { Motion motions[]; };
uniform int u_MotionCount = -1;
uniform vec2 u_PreviousJitter;

uniform mat4 u_CurrUnjitterMatrix;
uniform mat4 u_PrevReprojMatrix;
uniform int u_PrevValid;
uniform float u_NearPlane;
uniform float u_FarPlane;

int FindMotion(uint id)
{
    int lo = 0, hi = u_MotionCount;
    while (lo < hi)
    {
        int mid = lo + (hi - lo) / 2;
        uint key = motions[mid].entity.x;
        if (key == id) return mid;
        if (key < id) lo = mid + 1;
        else hi = mid;
    }
    return -1;
}

bool HasNeighbor(usampler2D ids, vec2 uv, uint id)
{
    vec2 delta = 0.5 / vec2(textureSize(ids, 0));
    return any(equal(textureGather(ids, uv - delta), uvec4(id))) ||
           any(equal(textureGather(ids, uv + delta), uvec4(id))) ||
           any(equal(textureGather(ids, uv + vec2(delta.x, -delta.y)), uvec4(id))) ||
           any(equal(textureGather(ids, uv + vec2(-delta.x, delta.y)), uvec4(id)));
}

void main()
{
    float depth = texture(u_DepthTexture, TexCoords).r;
    outLinearDepth = LinearizeDepth(depth, u_NearPlane, u_FarPlane);
    outEntity = u_MotionCount < 0 || depth >= 1.0 ? 0u : texture(u_Entity, TexCoords).r;
    outVelocity = vec4(0.0);

    if (u_PrevValid == 0)
    {
        return;
    }

    vec4 clipPos = vec4(TexCoords * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 currClip = u_CurrUnjitterMatrix * clipPos;
    vec4 cameraClip = u_PrevReprojMatrix * clipPos;
    int index = depth < 1.0 ? FindMotion(outEntity) : -1;
    vec4 prevClip = index >= 0 ? motions[index].reprojection * clipPos : cameraClip;

    if (currClip.w <= 1e-5 || prevClip.w <= 1e-5)
    {
        return;
    }

    vec2 currUV = (currClip.xy / currClip.w) * 0.5 + 0.5;
    vec2 prevUV = (prevClip.xy / prevClip.w) * 0.5 + 0.5;

    vec2 size = vec2(textureSize(u_DepthTexture, 0));
    outVelocity.xy = currUV - prevUV;
    if (index >= 0)
    {
        vec2 cameraUV = cameraClip.xy / max(cameraClip.w, 1e-5) * 0.5 + 0.5;
        outVelocity.z = min(length((prevUV - cameraUV) * size), 2048.0);
    }
    if (u_MotionCount < 0)
    {
        outVelocity.w = 1.0;
        return;
    }

    vec2 uv = prevUV - 0.5 * u_PreviousJitter;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))
        return;
    uint previous = texture(u_PreviousEntity, uv).r;
    if (previous != outEntity && (index >= 0 || FindMotion(previous) >= 0))
        return;

    float speed = length(outVelocity.xy * size);
    if (index < 0 && speed <= 0.02)
    {
        if (previous != outEntity && !HasNeighbor(u_PreviousEntity, uv, outEntity) &&
            !HasNeighbor(u_Entity, TexCoords, previous))
            return;
        outVelocity.w = 1.0;
        return;
    }

    float expected = LinearizeDepth(prevClip.z / prevClip.w * 0.5 + 0.5, u_NearPlane, u_FarPlane);
    vec4 depths = textureGather(u_PreviousDepth, uv);
    uvec4 ids = textureGather(u_PreviousEntity, uv);
    vec4 error = abs(depths - expected) / max(max(depths, vec4(expected)), vec4(0.25));
    vec4 valid = (1.0 - smoothstep(0.01, 0.06, error)) * vec4(equal(ids, uvec4(outEntity)));
    vec2 f = fract(uv * size - 0.5);
    vec4 weights = vec4(1.0 - f.x, f.x, f.x, 1.0 - f.x) * vec4(f.y, f.y, 1.0 - f.y, 1.0 - f.y);
    float coverage = dot(valid, weights);
    float confidence = smoothstep(0.05, 0.85, coverage);
    if (index < 0 && previous == outEntity)
        confidence = mix(1.0, confidence, smoothstep(0.02, 0.5, speed));
    outVelocity.w = confidence;
}
