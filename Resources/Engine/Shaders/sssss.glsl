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

layout(location = 0) out vec4 FragColor;
in vec2 TexCoords;

#include "Common/Camera.glsl"
#include "Common/Depth.glsl"

layout(binding = 0) uniform sampler2D u_ColorTexture;
layout(binding = 1) uniform sampler2D u_DepthTexture;
layout(binding = 2) uniform sampler2D u_SSSTexture;

uniform vec2 u_Direction;
uniform int u_PassIndex;

const float kOffsets[11] = float[11](
    -1.0, -0.72, -0.48, -0.28, -0.12, 0.0, 0.12, 0.28, 0.48, 0.72, 1.0
);

const vec3 kSkinWeights[11] = vec3[11](
    vec3(0.05, 0.00, 0.00),
    vec3(0.07, 0.00, 0.00),
    vec3(0.08, 0.03, 0.00),
    vec3(0.10, 0.08, 0.02),
    vec3(0.12, 0.17, 0.12),
    vec3(0.16, 0.44, 0.72),
    vec3(0.12, 0.17, 0.12),
    vec3(0.10, 0.08, 0.02),
    vec3(0.08, 0.03, 0.00),
    vec3(0.07, 0.00, 0.00),
    vec3(0.05, 0.00, 0.00)
);

const float kStandardWeights[11] = float[11](
    0.015, 0.035, 0.07, 0.11, 0.16, 0.22, 0.16, 0.11, 0.07, 0.035, 0.015
);

void main()
{
    float rawSSS = texture(u_SSSTexture, TexCoords).r;
    if (rawSSS <= 0.002)
    {
        if (u_PassIndex == 1)
            discard;
        FragColor = texture(u_ColorTexture, TexCoords);
        return;
    }

    float centerDepthRaw = texture(u_DepthTexture, TexCoords).r;
    if (centerDepthRaw >= 0.999999)
    {
        if (u_PassIndex == 1)
            discard;
        FragColor = texture(u_ColorTexture, TexCoords);
        return;
    }

    vec4 centerColor = texture(u_ColorTexture, TexCoords);
    bool isSkin = rawSSS > 0.502;
    float sssStrength = isSkin
        ? clamp((rawSSS - 0.5) * 2.0, 0.0, 1.0)
        : clamp(rawSSS * 2.0, 0.0, 1.0);

    float centerZ = LinearizeDepth(centerDepthRaw, nearPlane, farPlane);
    float projScale = abs(projection[1][1]);
    float blurRadiusUV = min(sssStrength * 0.035 * projScale / max(centerZ, 0.1), 0.045);

    vec2 aspectCorrection = vec2(windowSize.y / max(windowSize.x, 1.0), 1.0);
    vec2 stepUV = u_Direction * blurRadiusUV * aspectCorrection;
    float invDepthThreshold = 1.0 / max(0.02, centerZ * 0.035);

    vec3 accum = centerColor.rgb * (isSkin ? kSkinWeights[5] : vec3(kStandardWeights[5]));

    for (int i = 0; i < 11; ++i)
    {
        if (i == 5)
            continue;

        vec2 sampleUV = clamp(TexCoords + stepUV * kOffsets[i], vec2(0.001), vec2(0.999));
        float sampleSSS = texture(u_SSSTexture, sampleUV).r;
        float sampleDepthRaw = texture(u_DepthTexture, sampleUV).r;
        float sampleZ = LinearizeDepth(sampleDepthRaw, nearPlane, farPlane);

        float depthFactor = clamp(1.0 - abs(centerZ - sampleZ) * invDepthThreshold, 0.0, 1.0);
        float valid = (sampleSSS > 0.002) ? depthFactor : 0.0;

        vec3 tapColor = mix(centerColor.rgb, texture(u_ColorTexture, sampleUV).rgb, valid);
        vec3 w = isSkin ? kSkinWeights[i] : vec3(kStandardWeights[i]);
        accum += tapColor * w;
    }

    float maxChan = max(centerColor.r, max(centerColor.g, centerColor.b));
    float specPreserve = smoothstep(1.0, 2.5, maxChan);
    float effectiveBlend = sssStrength * (1.0 - specPreserve * 0.7);
    vec3 finalColor = mix(centerColor.rgb, accum, effectiveBlend);
    FragColor = vec4(finalColor, centerColor.a);
}
