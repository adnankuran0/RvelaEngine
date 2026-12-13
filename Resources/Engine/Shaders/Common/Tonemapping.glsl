#ifndef TONEMAPPING_GLSL
#define TONEMAPPING_GLSL

vec3 ACESFilm(vec3 x)
{
    x = max(x, vec3(0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 AgXDefaultContrastApprox(vec3 x)
{
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return + 15.5     * x4 * x2
           - 40.14    * x4 * x
           + 31.96    * x4
           - 6.868    * x2 * x
           + 0.4298   * x2
           + 0.1191   * x
           - 0.00232;
}

vec3 TonemapAgX(vec3 color)
{
    const mat3 agxMat = mat3(
        0.842479062253094,  0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772,  0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104
    );
    const mat3 agxMatInv = mat3(
         1.19687900512017,   -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368,  1.15190312990417,   -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433,  1.15107367264116
    );
    const float minEv = -12.47393;
    const float maxEv = 4.026069;

    color = max(color, vec3(0.0));
    color = agxMat * color;
    color = clamp(log2(max(color, vec3(1e-6))), minEv, maxEv);
    color = (color - minEv) / (maxEv - minEv);
    color = AgXDefaultContrastApprox(color);
    color = agxMatInv * color;
    return pow(clamp(color, 0.0, 1.0), vec3(2.2));
}

vec3 TonemapPBRNeutral(vec3 color)
{
    color = max(color, vec3(0.0));
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;

    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    color -= offset;

    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression)
        return color;

    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    color *= newPeak / peak;

    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return mix(color, vec3(newPeak), g);
}

vec3 Uncharted2Partial(vec3 x)
{
    const float A = 0.15;
    const float B = 0.50;
    const float C = 0.10;
    const float D = 0.20;
    const float E = 0.02;
    const float F = 0.30;
    return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F;
}

vec3 TonemapFilmic(vec3 color)
{
    const float W = 11.2;
    vec3 curr = Uncharted2Partial(max(color, vec3(0.0)) * 2.0);
    vec3 whiteScale = vec3(1.0) / Uncharted2Partial(vec3(W));
    return clamp(curr * whiteScale, 0.0, 1.0);
}

vec3 TonemapReinhard(vec3 color)
{
    color = max(color, vec3(0.0));
    return color / (vec3(1.0) + color);
}

vec3 ApplyTonemap(vec3 color, int mode)
{
    if (mode == 0)
        return clamp(color, 0.0, 1.0);
    if (mode == 1)
        return ACESFilm(color);
    if (mode == 2)
        return TonemapAgX(color);
    if (mode == 3)
        return TonemapPBRNeutral(color);
    if (mode == 4)
        return TonemapFilmic(color);
    if (mode == 5)
        return TonemapReinhard(color);
    return ACESFilm(color);
}

vec3 LinearToGamma(vec3 color, float gamma)
{
    return pow(max(color, vec3(0.0)), vec3(1.0 / max(gamma, 0.1)));
}

vec3 LinearToSRGB(vec3 color)
{
    return pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
}

vec3 SRGBToLinear(vec3 color)
{
    return pow(max(color, vec3(0.0)), vec3(2.2));
}

#endif