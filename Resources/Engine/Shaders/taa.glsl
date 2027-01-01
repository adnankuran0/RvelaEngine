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
layout(binding = 3) uniform sampler2D u_DepthTex;

uniform vec2 u_TexelSize;
uniform int u_HistoryValid;
uniform float u_Sharpness;

vec3 SampleHistoryCatmullRom(sampler2D tex, vec2 uv, vec2 texelSize)
{
    vec2 texSize = 1.0 / texelSize;
    vec2 samplePos = uv * texSize;
    vec2 texPos1 = floor(samplePos - 0.5) + 0.5;
    vec2 f = samplePos - texPos1;

    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);

    vec2 w12 = w1 + w2;
    vec2 offset12 = w2 / max(w12, vec2(1e-5));

    vec2 minUV = texelSize * 0.5;
    vec2 maxUV = vec2(1.0) - minUV;
    vec2 texPos0 = clamp((texPos1 - 1.0) * texelSize, minUV, maxUV);
    vec2 texPos3 = clamp((texPos1 + 2.0) * texelSize, minUV, maxUV);
    vec2 texPos12 = clamp((texPos1 + offset12) * texelSize, minUV, maxUV);

    vec3 s0 = ReinhardWeight(SanitizeHDR(texture(tex, vec2(texPos12.x, texPos0.y)).rgb));
    vec3 s1 = ReinhardWeight(SanitizeHDR(texture(tex, vec2(texPos0.x,  texPos12.y)).rgb));
    vec3 s2 = ReinhardWeight(SanitizeHDR(texture(tex, vec2(texPos12.x, texPos12.y)).rgb));
    vec3 s3 = ReinhardWeight(SanitizeHDR(texture(tex, vec2(texPos3.x,  texPos12.y)).rgb));
    vec3 s4 = ReinhardWeight(SanitizeHDR(texture(tex, vec2(texPos12.x, texPos3.y)).rgb));

    float wt0 = w12.x * w0.y;
    float wt1 = w0.x  * w12.y;
    float wt2 = w12.x * w12.y;
    float wt3 = w3.x  * w12.y;
    float wt4 = w12.x * w3.y;

    vec3 result = (s0 * wt0 + s1 * wt1 + s2 * wt2 + s3 * wt3 + s4 * wt4) / max(wt0 + wt1 + wt2 + wt3 + wt4, 1e-5);
    vec3 minSample = min(s2, min(min(s0, s1), min(s3, s4)));
    vec3 maxSample = max(s2, max(max(s0, s1), max(s3, s4)));
    return clamp(result, minSample, maxSample);
}

void main()
{
    vec4 currentSample = texture(u_CurrentTex, TexCoords);
    vec3 currentColor = SanitizeHDR(currentSample.rgb);

    if (u_HistoryValid == 0)
    {
        FragColor = vec4(currentColor, currentSample.a);
        return;
    }

    vec4 surface = texelFetch(u_VelocityTex, ivec2(gl_FragCoord.xy), 0);
    if (surface.w <= 0.001)
    {
        FragColor = vec4(currentColor, currentSample.a);
        return;
    }
    vec2 prevUV = TexCoords - surface.xy;

    if (prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0)
    {
        FragColor = vec4(currentColor, currentSample.a);
        return;
    }

    vec3 m1 = vec3(0.0);
    vec3 m2 = vec3(0.0);
    vec3 crossAvg = vec3(0.0);
    vec3 currentYCoCg = RGBToYCoCg(ReinhardWeight(currentColor));

    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            vec3 c = (x == 0 && y == 0)
                ? currentColor
                : SanitizeHDR(texture(u_CurrentTex, TexCoords + vec2(x, y) * u_TexelSize).rgb);
            vec3 ycocg = RGBToYCoCg(ReinhardWeight(c));

            float w = (x == 0 && y == 0) ? 0.25 : ((x == 0 || y == 0) ? 0.125 : 0.0625);
            m1 += ycocg * w;
            m2 += (ycocg * ycocg) * w;

            if ((x == 0) != (y == 0))
            {
                crossAvg += ycocg * 0.25;
            }
        }
    }

    vec3 sigma = sqrt(max(m2 - m1 * m1, vec3(0.0)));

    float speed = TemporalSpeed(surface, textureSize(u_VelocityTex, 0));
    vec3 history = RGBToYCoCg(SampleHistoryCatmullRom(u_HistoryTex, prevUV, u_TexelSize));
    float mismatch = TemporalMismatch(currentYCoCg, history);
    float moving = TemporalResponse(speed, mismatch);
    float fast = smoothstep(0.5, 3.0, speed);
    float gamma = mix(1.8, 1.15, moving) - 0.25 * fast;
    vec3 clippedHistoryYCoCg = ClipAABB(m1 - gamma * sigma, m1 + gamma * sigma, history);

    float outside = TemporalMismatch(clippedHistoryYCoCg, history);
    float clipWeight = max(moving, smoothstep(0.04, 0.20, length(history - clippedHistoryYCoCg)));
    clippedHistoryYCoCg = mix(history, clippedHistoryYCoCg, mix(0.08, 1.0, clipWeight));

    float isolated = IsolatedSample(currentYCoCg.x, m1.x, m2.x);
    float stationaryWeight = mix(0.97, 0.99, isolated);
    float movingWeight = mix(0.72, 0.48, fast) * (1.0 - 0.85 * max(mismatch, outside));
    float blendFactor = surface.w * mix(stationaryWeight, movingWeight, moving);
    vec3 filteredCurrentYCoCg = currentYCoCg;

    if (u_Sharpness > 0.001)
    {
        vec3 filteredRGB = max(YCoCgToRGB(filteredCurrentYCoCg), vec3(0.0));
        float maxComp = max(filteredRGB.r, max(filteredRGB.g, filteredRGB.b));
        float hdrAtten = 1.0 - smoothstep(0.65, 0.88, maxComp);
        float distantFactor = smoothstep(0.92, 0.998, texture(u_DepthTex, TexCoords).r);
        float sharpAtten = hdrAtten * (1.0 - distantFactor * 0.65) * (1.0 - smoothstep(0.08, 0.25, sigma.x) * 0.6);
        float sharpAmount = u_Sharpness * 0.5 * sharpAtten * (1.0 - isolated);
        vec3 crossRGB = max(YCoCgToRGB(crossAvg), vec3(0.0));
        vec3 detail = filteredRGB - crossRGB;
        vec3 sharpened = clamp(filteredRGB + detail * sharpAmount, vec3(0.0), max(filteredRGB, vec3(0.95)));
        filteredCurrentYCoCg = RGBToYCoCg(sharpened);
    }

    vec3 resolvedYCoCg = mix(filteredCurrentYCoCg, clippedHistoryYCoCg, blendFactor);
    vec3 resolvedTonemapped = max(YCoCgToRGB(resolvedYCoCg), vec3(0.0));
    vec3 resolvedRGB = InvReinhardWeight(resolvedTonemapped);
    FragColor = vec4(resolvedRGB, currentSample.a);
}
