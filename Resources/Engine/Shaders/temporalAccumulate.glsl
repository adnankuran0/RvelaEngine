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

#include "Common/Temporal.glsl"

in vec2 TexCoords;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_CurrentTex;
layout(binding = 1) uniform sampler2D u_HistoryTex;
layout(binding = 2) uniform sampler2D u_VelocityTex;
layout(binding = 3) uniform sampler2D u_CurrDepthTex;
layout(binding = 4) uniform sampler2D u_PrevDepthTex;

uniform vec2 u_TexelSize;
uniform int u_HistoryValid;
uniform float u_BlendFactor;
uniform float u_DepthThreshold;
uniform float u_ClampGamma;

void main()
{
    vec4 rawCurr = texture(u_CurrentTex, TexCoords);
    vec4 current = vec4(SanitizeHDR(rawCurr.rgb), max(SanitizeFloat(rawCurr.a), 0.0));

    if (u_HistoryValid == 0)
    {
        FragColor = current;
        return;
    }

    vec2 velocity = texture(u_VelocityTex, TexCoords).rg;
    vec2 prevUV = TexCoords - velocity;

    if (prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0)
    {
        FragColor = current;
        return;
    }

    float currDepth = texture(u_CurrDepthTex, TexCoords).r;
    vec4 prevDepths = textureGather(u_PrevDepthTex, prevUV, 0);
    vec4 relDiffs = abs(vec4(currDepth) - prevDepths) / max(max(vec4(currDepth), prevDepths), vec4(0.1));
    float minRelDiff = min(min(relDiffs.x, relDiffs.y), min(relDiffs.z, relDiffs.w));

    float disocclusion = 1.0 - smoothstep(u_DepthThreshold * 0.5, u_DepthThreshold * 1.25, minRelDiff);
    if (disocclusion <= 0.001)
    {
        FragColor = current;
        return;
    }

    vec3 m1RGB = vec3(0.0);
    vec3 m2RGB = vec3(0.0);
    float m1A = 0.0;
    float m2A = 0.0;

    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            vec4 s = (x == 0 && y == 0)
                ? current
                : max(texture(u_CurrentTex, TexCoords + vec2(float(x), float(y)) * u_TexelSize), vec4(0.0));
            vec3 ycocg = RGBToYCoCg(ReinhardWeight(s.rgb));

            float w = (x == 0 && y == 0) ? 0.25 : ((x == 0 || y == 0) ? 0.125 : 0.0625);
            m1RGB += ycocg * w;
            m2RGB += (ycocg * ycocg) * w;
            m1A += s.a * w;
            m2A += (s.a * s.a) * w;
        }
    }

    vec3 sigmaRGB = sqrt(max(m2RGB - m1RGB * m1RGB, vec3(0.0)));
    float sigmaA = sqrt(max(m2A - m1A * m1A, 0.0));

    float pixelSpeed = length(velocity / u_TexelSize);
    float motionFactor = clamp(pixelSpeed * 0.08, 0.0, 1.0);
    float gamma = u_ClampGamma * mix(1.15, 0.85, motionFactor);

    vec3 aabbMin = m1RGB - gamma * sigmaRGB;
    vec3 aabbMax = m1RGB + gamma * sigmaRGB;
    float clampMinA = m1A - gamma * sigmaA;
    float clampMaxA = m1A + gamma * sigmaA;

    vec4 rawHist = texture(u_HistoryTex, prevUV);
    vec4 history = vec4(SanitizeHDR(rawHist.rgb), max(SanitizeFloat(rawHist.a), 0.0));
    vec3 historyYCoCg = RGBToYCoCg(ReinhardWeight(history.rgb));
    vec3 clippedHistoryYCoCg = ClipAABB(aabbMin, aabbMax, historyYCoCg);
    float clampedHistoryA = clamp(history.a, clampMinA, clampMaxA);

    vec3 currentYCoCg = RGBToYCoCg(ReinhardWeight(current.rgb));
    float spikeDist = max(abs(currentYCoCg.x - m1RGB.x) - (2.0 * sigmaRGB.x + 0.02), 0.0);
    vec3 filteredCurrentYCoCg = mix(currentYCoCg, m1RGB, clamp(spikeDist * 3.0, 0.0, 0.6));

    float lumaDiff = abs(filteredCurrentYCoCg.x - clippedHistoryYCoCg.x);
    float flickerBoost = smoothstep(0.02, 0.2, lumaDiff) * (1.0 - motionFactor);

    float motionDamp = mix(1.0, 0.72, motionFactor);
    float alpha = clamp(u_BlendFactor * disocclusion * motionDamp, 0.0, 0.96);
    alpha = mix(alpha, min(0.95, alpha + 0.06), flickerBoost * disocclusion);

    vec3 resolvedYCoCg = mix(filteredCurrentYCoCg, clippedHistoryYCoCg, alpha);
    vec3 resolvedRGB = InvReinhardWeight(YCoCgToRGB(resolvedYCoCg));
    float resolvedA = mix(current.a, clampedHistoryA, alpha);

    FragColor = vec4(resolvedRGB, resolvedA);
}
