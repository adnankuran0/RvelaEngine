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

    // 5-tap X-pattern closest depth dilation
    float closestDepth = texture(u_DepthTex, TexCoords).r;
    vec2 closestOffset = vec2(0.0);
    const vec2 diagOffsets[4] = vec2[4](
        vec2(-1.0, -1.0),
        vec2( 1.0, -1.0),
        vec2(-1.0,  1.0),
        vec2( 1.0,  1.0)
    );
    for (int i = 0; i < 4; ++i)
    {
        vec2 off = diagOffsets[i] * u_TexelSize;
        float d = texture(u_DepthTex, TexCoords + off).r;
        if (d < closestDepth)
        {
            closestDepth = d;
            closestOffset = off;
        }
    }

    vec4 surface = texelFetch(u_VelocityTex, ivec2(gl_FragCoord.xy), 0);
    vec4 foreground = texture(u_VelocityTex, TexCoords + closestOffset);
    float objectMotion = smoothstep(0.02, 0.5, max(surface.z, foreground.z));
    vec2 velocity = mix(foreground.xy, surface.xy, objectMotion);
    vec2 prevUV = TexCoords - velocity;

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
                : max(texture(u_CurrentTex, TexCoords + vec2(float(x), float(y)) * u_TexelSize).rgb, vec3(0.0));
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

    float pixelSpeed = length(velocity / u_TexelSize);
    float motionFactor = smoothstep(0.15, 3.0, pixelSpeed);
    float distantFactor = smoothstep(0.92, 0.998, closestDepth);

    float baseGamma = mix(1.35, 0.9, motionFactor);
    float gamma = mix(baseGamma, 2.0, distantFactor * (1.0 - motionFactor));
    vec3 aabbMin = m1 - gamma * sigma;
    vec3 aabbMax = m1 + gamma * sigma;

    vec3 historyTonemapped = SampleHistoryCatmullRom(u_HistoryTex, prevUV, u_TexelSize);
    vec3 historyYCoCg = RGBToYCoCg(historyTonemapped);
    vec3 clippedHistoryYCoCg = ClipAABB(aabbMin, aabbMax, historyYCoCg);

    float clipDist = length(historyYCoCg - clippedHistoryYCoCg);
    float clipFactor = clamp(clipDist * 4.0, 0.0, 1.0);

    float rejection = max(objectMotion, max(smoothstep(0.02, 0.5, pixelSpeed), smoothstep(0.08, 0.3, clipDist)));
    clippedHistoryYCoCg = mix(historyYCoCg, clippedHistoryYCoCg, mix(0.04, 1.0, rejection));

    // Suppress extreme single-pixel HDR fireflies on foliage edges
    float spikeDist = max(abs(currentYCoCg.x - m1.x) - (1.8 * sigma.x + 0.03), 0.0);
    float spikeWeight = clamp(spikeDist * 3.5, 0.0, 0.65) * mix(0.2, 0.85, distantFactor);
    vec3 filteredCurrentYCoCg = mix(currentYCoCg, m1, spikeWeight);

    float lumaDiff = abs(filteredCurrentYCoCg.x - clippedHistoryYCoCg.x);
    float flickerDamp = smoothstep(0.015, 0.18, lumaDiff) * (1.0 - motionFactor);

    float blendFactor = mix(0.92, 0.58, motionFactor);
    blendFactor = mix(blendFactor, 0.45, clipFactor * motionFactor * 0.6);
    blendFactor = mix(blendFactor, 0.965, flickerDamp * 0.75);
    blendFactor = mix(0.97, blendFactor, rejection);
    float mismatch = smoothstep(0.05, 0.35, clipDist / max(0.01, m1.x));
    blendFactor *= surface.w * (1.0 - objectMotion * mismatch);
    filteredCurrentYCoCg = mix(filteredCurrentYCoCg, m1, 0.25 * (1.0 - surface.w));

    if (u_Sharpness > 0.001)
    {
        vec3 filteredRGB = max(YCoCgToRGB(filteredCurrentYCoCg), vec3(0.0));
        float maxComp = max(filteredRGB.r, max(filteredRGB.g, filteredRGB.b));
        float hdrAtten = 1.0 - smoothstep(0.65, 0.88, maxComp);
        float sharpAtten = hdrAtten * (1.0 - distantFactor * 0.65) * (1.0 - smoothstep(0.08, 0.25, sigma.x) * 0.6);
        float sharpAmount = u_Sharpness * 0.5 * sharpAtten;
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
