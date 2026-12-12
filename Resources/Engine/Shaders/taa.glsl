#shader vertex
#version 460 core

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main()
{
    TexCoords = aTexCoords;
    gl_Position = vec4(aPos, 0.0, 1.0);
}

#shader fragment
#version 460 core

in vec2 TexCoords;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_CurrentTex;
layout(binding = 1) uniform sampler2D u_HistoryTex;
layout(binding = 2) uniform sampler2D u_VelocityTex;
layout(binding = 3) uniform sampler2D u_DepthTex;

uniform vec2 u_TexelSize;
uniform int u_HistoryValid;
uniform float u_Sharpness;

vec3 RGBToYCoCg(vec3 c)
{
    return vec3(
         0.25 * c.r + 0.5 * c.g + 0.25 * c.b,
         0.5  * c.r             - 0.5  * c.b,
        -0.25 * c.r + 0.5 * c.g - 0.25 * c.b
    );
}

vec3 YCoCgToRGB(vec3 c)
{
    float tmp = c.x - c.z;
    return vec3(tmp + c.y, c.x + c.z, tmp - c.y);
}

vec3 ReinhardWeight(vec3 c)
{
    vec3 s = max(c, vec3(0.0));
    return s / (1.0 + max(s.r, max(s.g, s.b)));
}

vec3 InvReinhardWeight(vec3 c)
{
    vec3 s = max(c, vec3(0.0));
    return s / max(1.0 - max(s.r, max(s.g, s.b)), 1e-3);
}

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

    vec2 texPos0 = (texPos1 - 1.0) * texelSize;
    vec2 texPos3 = (texPos1 + 2.0) * texelSize;
    vec2 texPos12 = (texPos1 + offset12) * texelSize;

    vec3 result = vec3(0.0);
    result += texture(tex, vec2(texPos12.x, texPos0.y)).rgb * (w12.x * w0.y);
    result += texture(tex, vec2(texPos0.x,  texPos12.y)).rgb * (w0.x * w12.y);
    result += texture(tex, vec2(texPos12.x, texPos12.y)).rgb * (w12.x * w12.y);
    result += texture(tex, vec2(texPos3.x,  texPos12.y)).rgb * (w3.x * w12.y);
    result += texture(tex, vec2(texPos12.x, texPos3.y)).rgb * (w12.x * w3.y);

    float totalWeight = (w12.x * w0.y) + (w0.x * w12.y) + (w12.x * w12.y) + (w3.x * w12.y) + (w12.x * w3.y);
    return max(result / max(totalWeight, 1e-5), vec3(0.0));
}

vec3 ClipAABB(vec3 aabbMin, vec3 aabbMax, vec3 history)
{
    vec3 pClip = 0.5 * (aabbMax + aabbMin);
    vec3 eClip = 0.5 * (aabbMax - aabbMin) + 1e-5;

    vec3 vClip = history - pClip;
    vec3 vUnit = vClip / eClip;
    vec3 aUnit = abs(vUnit);
    float maxUnit = max(aUnit.x, max(aUnit.y, aUnit.z));

    if (maxUnit > 1.0)
        return pClip + vClip / maxUnit;
    return history;
}

void main()
{
    vec4 currentSample = texture(u_CurrentTex, TexCoords);
    vec3 currentColor = max(currentSample.rgb, vec3(0.0));

    if (u_HistoryValid == 0)
    {
        FragColor = vec4(currentColor, currentSample.a);
        return;
    }

    float closestDepth = 1.0;
    vec2 closestOffset = vec2(0.0);
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            vec2 off = vec2(float(x), float(y)) * u_TexelSize;
            float d = texture(u_DepthTex, TexCoords + off).r;
            if (d < closestDepth)
            {
                closestDepth = d;
                closestOffset = off;
            }
        }
    }

    vec2 velocity = texture(u_VelocityTex, TexCoords + closestOffset).rg;
    vec2 prevUV = TexCoords - velocity;

    if (prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0)
    {
        FragColor = vec4(currentColor, currentSample.a);
        return;
    }

    vec3 m1 = vec3(0.0);
    vec3 m2 = vec3(0.0);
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
        }
    }

    vec3 sigma = sqrt(max(m2 - m1 * m1, vec3(0.0)));

    float pixelSpeed = length(velocity / u_TexelSize);
    float motionFactor = clamp(pixelSpeed * 0.08, 0.0, 1.0);
    float distantFactor = smoothstep(0.95, 0.999, closestDepth);

    float baseGamma = mix(1.5, 1.05, motionFactor);
    float gamma = mix(baseGamma, 2.0, distantFactor * 0.65);
    vec3 aabbMin = m1 - gamma * sigma;
    vec3 aabbMax = m1 + gamma * sigma;

    vec3 historyRGB = SampleHistoryCatmullRom(u_HistoryTex, prevUV, u_TexelSize);
    vec3 historyYCoCg = RGBToYCoCg(ReinhardWeight(historyRGB));
    vec3 clippedHistoryYCoCg = ClipAABB(aabbMin, aabbMax, historyYCoCg);

    float spikeDist = max(abs(currentYCoCg.x - m1.x) - (1.5 * sigma.x + 0.02), 0.0);
    float spikeWeight = clamp(spikeDist * 4.0, 0.0, 0.65) * mix(0.35, 0.85, distantFactor);
    vec3 filteredCurrentYCoCg = mix(currentYCoCg, m1, spikeWeight);

    float lumaDiff = abs(filteredCurrentYCoCg.x - clippedHistoryYCoCg.x);
    float flickerDamp = smoothstep(0.015, 0.2, lumaDiff) * max(1.0 - motionFactor, distantFactor * 0.85);
    float blendFactor = mix(0.95, 0.84, clamp(pixelSpeed * 0.04, 0.0, 1.0));
    blendFactor = mix(blendFactor, 0.975, flickerDamp * 0.75);
    blendFactor = max(blendFactor, mix(0.88, 0.965, distantFactor * smoothstep(0.02, 0.15, sigma.x)));

    vec3 resolvedYCoCg = mix(filteredCurrentYCoCg, clippedHistoryYCoCg, blendFactor);
    vec3 resolvedRGB = max(InvReinhardWeight(YCoCgToRGB(resolvedYCoCg)), vec3(0.0));
    FragColor = vec4(resolvedRGB, currentSample.a);
}
