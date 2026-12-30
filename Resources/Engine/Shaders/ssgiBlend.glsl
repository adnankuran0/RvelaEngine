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

in vec2 TexCoords;
out vec4 FragColor;

#include "Common/Camera.glsl"
#include "Common/Depth.glsl"

layout(binding = 0) uniform sampler2D u_SSGITexture;
layout(binding = 1) uniform sampler2D gDepth;
layout(binding = 2) uniform sampler2D gNormal;
layout(binding = 3) uniform sampler2D gMetallic;

uniform vec2 u_TexelSize;

void main()
{
    float centerDepth = texture(gDepth, TexCoords).r;
    if (centerDepth >= 0.999999)
        discard;

    vec3 rawCenterN = texture(gNormal, TexCoords).xyz;
    if (dot(rawCenterN, rawCenterN) < 1e-6)
        discard;

    vec3 centerNormal = normalize(rawCenterN);
    float centerLinearDepth = -ReconstructViewZ(centerDepth, invProjection);

    const float spatialWeights[2] = float[2](1.0, 0.70710678);
    vec2 stride = u_TexelSize * 1.25;

    vec3 result = texture(u_SSGITexture, TexCoords).rgb;
    float totalWeight = 1.0;

    // 9-tap 3x3 bilateral filter with strided half-res footprint
    for (int x = -1; x <= 1; ++x)
    {
        float wx = spatialWeights[abs(x)];
        for (int y = -1; y <= 1; ++y)
        {
            if (x == 0 && y == 0) continue;

            vec2 sampleUV = TexCoords + vec2(float(x), float(y)) * stride;
            float sampleDepth = texture(gDepth, sampleUV).r;
            if (sampleDepth >= 0.999999)
                continue;

            float sampleLinearDepth = -ReconstructViewZ(sampleDepth, invProjection);
            float relDepthDiff = abs(centerLinearDepth - sampleLinearDepth) / max(centerLinearDepth, 0.1);
            float depthWeight = exp(-relDepthDiff * 16.0);
            if (depthWeight < 0.01)
                continue;

            vec3 rawSampleN = texture(gNormal, sampleUV).xyz;
            if (dot(rawSampleN, rawSampleN) < 1e-6)
                continue;

            float nw = max(0.0, dot(centerNormal, normalize(rawSampleN)));
            nw *= nw;
            nw *= nw;

            float weight = depthWeight * nw * (wx * spatialWeights[abs(y)]);
            result += texture(u_SSGITexture, sampleUV).rgb * weight;
            totalWeight += weight;
        }
    }

    result /= totalWeight;
    result *= (1.0 - clamp(texture(gMetallic, TexCoords).r, 0.0, 1.0));
    // Never add a non-finite contribution to the lit scene.
    if (!(dot(result, vec3(0.3333)) > 0.0001) || any(isinf(result)))
        discard;

    FragColor = vec4(result, 1.0);
}
