#ifndef POST_PROCESS_GLSL
#define POST_PROCESS_GLSL

#include "Color.glsl"

vec3 ChromaticAberration(sampler2D tex, vec2 uv, float strength)
{
    vec2 direction = uv - 0.5;
    direction *= length(direction);

    vec2 uvRed  = clamp(uv + direction * strength, 0.0, 1.0);
    vec2 uvBlue = clamp(uv - direction * strength, 0.0, 1.0);

    float r = texture(tex, uvRed).r;
    float g = texture(tex, uv).g;
    float b = texture(tex, uvBlue).b;

    return vec3(r, g, b);
}

float Vignette(vec2 uv, float intensity, float smoothness)
{
    vec2 d = uv - vec2(0.5);
    float dist = length(d);

    float innerRadius = mix(0.55, 0.10, smoothness);
    float outerRadius = mix(0.60, 0.90, smoothness);

    float vignette = smoothstep(innerRadius, outerRadius, dist);
    return 1.0 - vignette * intensity;
}

vec3 AdjustColor(vec3 color, float brightness, float contrast, float saturation)
{
    color += brightness;
    color = (color - 0.5) * contrast + 0.5;
    vec3 luminance = vec3(Luminance(color));
    color = mix(luminance, color, saturation);
    return max(color, vec3(0.0));
}

vec3 SampleLUT(sampler2D lutTex, vec3 color)
{
    color = clamp(color, 0.0, 1.0);
    vec2 size = vec2(textureSize(lutTex, 0));
    float lutSize = min(size.x, size.y);
    if (lutSize < 2.0)
        return color;

    float blue = color.b * (lutSize - 1.0);
    float slice0 = floor(blue);
    float slice1 = min(slice0 + 1.0, lutSize - 1.0);
    float fractB = blue - slice0;

    float invWidth = 1.0 / size.x;
    float invHeight = 1.0 / size.y;
    vec2 uv0, uv1;
    if (size.x >= size.y)
    {
        uv0.x = (slice0 * lutSize + 0.5 + color.r * (lutSize - 1.0)) * invWidth;
        uv0.y = (0.5 + color.g * (lutSize - 1.0)) * invHeight;

        uv1.x = (slice1 * lutSize + 0.5 + color.r * (lutSize - 1.0)) * invWidth;
        uv1.y = uv0.y;
    }
    else
    {
        uv0.x = (0.5 + color.r * (lutSize - 1.0)) * invWidth;
        uv0.y = (slice0 * lutSize + 0.5 + color.g * (lutSize - 1.0)) * invHeight;

        uv1.x = uv0.x;
        uv1.y = (slice1 * lutSize + 0.5 + color.g * (lutSize - 1.0)) * invHeight;
    }

    vec3 col0 = textureLod(lutTex, uv0, 0.0).rgb;
    vec3 col1 = textureLod(lutTex, uv1, 0.0).rgb;

    return mix(col0, col1, fractB);
}

vec3 ApplyWhiteBalance(vec3 color, float temperature, float tint)
{
    float t1 = temperature * 10.0 / 6.0;
    float t2 = tint * 10.0 / 6.0;
    float x = 0.31271 - t1 * (t1 < 0.0 ? 0.1 : 0.05);
    float standardY = 2.87 * x - 3.0 * x * x - 0.27509507;
    float y = standardY + t2 * 0.05;

    vec3 w1 = vec3(0.949237, 1.03542, 1.08728);
    float Y = 1.0;
    float X = Y * x / max(y, 1e-4);
    float Z = Y * (1.0 - x - y) / max(y, 1e-4);
    float L = 0.7328 * X + 0.4296 * Y - 0.1624 * Z;
    float M = -0.7036 * X + 1.6975 * Y + 0.0061 * Z;
    float S = 0.0030 * X + 0.0136 * Y + 0.9834 * Z;
    vec3 w2 = vec3(L, M, S);

    vec3 balance = vec3(w1.x / max(w2.x, 1e-4), w1.y / max(w2.y, 1e-4), w1.z / max(w2.z, 1e-4));

    const mat3 lin2lms = mat3(
        3.90405e-1, 7.08416e-2, 2.31082e-2,
        5.49941e-1, 9.63172e-1, 1.28021e-1,
        8.92632e-3, 1.35775e-3, 9.36245e-1
    );
    const mat3 lms2lin = mat3(
         2.85847e+0, -2.10182e-1, -4.18120e-2,
        -1.62879e+0,  1.15820e+0, -1.18169e-1,
        -2.48910e-2,  3.24281e-4,  1.06867e+0
    );

    vec3 lms = lin2lms * color;
    lms *= balance;
    return max(lms2lin * lms, vec3(0.0));
}

vec3 ApplyHueShift(vec3 color, float hueShiftDegrees)
{
    float angle = radians(hueShiftDegrees);
    const vec3 k = vec3(0.57735027);
    float cosAngle = cos(angle);
    return max(color * cosAngle + cross(k, color) * sin(angle) + k * dot(k, color) * (1.0 - cosAngle), vec3(0.0));
}

vec3 ApplyVignette(vec3 color, vec2 uv, vec3 vignetteColor, float intensity, float smoothness, float roundness)
{
    vec2 d = abs(uv - vec2(0.5));
    float dist;
    if (roundness >= 0.999)
    {
        dist = length(d);
    }
    else
    {
        float p = mix(4.0, 2.0, clamp(roundness, 0.0, 1.0));
        vec2 safeD = max(d, vec2(1e-6));
        dist = pow(pow(safeD.x, p) + pow(safeD.y, p), 1.0 / p);
    }

    float innerRadius = mix(0.55, 0.10, smoothness);
    float outerRadius = mix(0.60, 0.90, smoothness);
    float v = smoothstep(innerRadius, outerRadius, dist) * clamp(intensity, 0.0, 1.0);
    return mix(color, vignetteColor, v);
}

float HashGrain(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 ApplyFilmGrain(vec3 color, vec2 fragCoord, float intensity, float response, float time)
{
    float seed = fract(time * 60.0);
    float n1 = HashGrain(fragCoord + vec2(seed * 173.3, seed * 311.7));
    float n2 = HashGrain(fragCoord + vec2(seed * 271.9 + 19.1, seed * 127.3 + 47.7));
    float noise = (n1 + n2 - 1.0);
    float lum = Luminance(color);
    float responseWeight = mix(1.0, 1.0 - clamp(lum, 0.0, 1.0), clamp(response, 0.0, 1.0));
    return color + vec3(noise * intensity * 0.15 * responseWeight);
}

vec3 ApplySharpen(sampler2D tex, vec2 uv, vec3 centerColor, float intensity)
{
    vec2 texel = 1.0 / vec2(textureSize(tex, 0));
    vec3 c = centerColor / (vec3(1.0) + centerColor);
    vec3 n = max(texture(tex, clamp(uv + vec2(0.0, texel.y), 0.0, 1.0)).rgb, vec3(0.0));
    vec3 s = max(texture(tex, clamp(uv - vec2(0.0, texel.y), 0.0, 1.0)).rgb, vec3(0.0));
    vec3 e = max(texture(tex, clamp(uv + vec2(texel.x, 0.0), 0.0, 1.0)).rgb, vec3(0.0));
    vec3 w = max(texture(tex, clamp(uv - vec2(texel.x, 0.0), 0.0, 1.0)).rgb, vec3(0.0));

    n = n / (vec3(1.0) + n);
    s = s / (vec3(1.0) + s);
    e = e / (vec3(1.0) + e);
    w = w / (vec3(1.0) + w);

    vec3 minCol = min(c, min(min(n, s), min(e, w)));
    vec3 maxCol = max(c, max(max(n, s), max(e, w)));
    vec3 amp = clamp(min(minCol, vec3(1.0) - maxCol) / max(maxCol, vec3(1e-5)), 0.0, 1.0);
    vec3 weight = sqrt(amp) * (-0.18 * clamp(intensity, 0.0, 1.0));

    vec3 result = (c + (n + s + e + w) * weight) / (vec3(1.0) + 4.0 * weight);
    result = clamp(result, 0.0, 0.9999);
    return result / (vec3(1.0) - result);
}

vec2 ApplyPixelizeUV(vec2 uv, vec2 screenSize, int pixelSize)
{
    float ps = max(float(pixelSize), 1.0);
    vec2 grid = max(floor(screenSize / ps), vec2(1.0));
    return (floor(uv * grid) + 0.5) / grid;
}

float Bayer4x4(vec2 coord)
{
    int x = int(mod(coord.x, 4.0));
    int y = int(mod(coord.y, 4.0));
    int idx = x + y * 4;
    const float bayer[16] = float[16](
         0.0 / 16.0,  8.0 / 16.0,  2.0 / 16.0, 10.0 / 16.0,
        12.0 / 16.0,  4.0 / 16.0, 14.0 / 16.0,  6.0 / 16.0,
         3.0 / 16.0, 11.0 / 16.0,  1.0 / 16.0,  9.0 / 16.0,
        15.0 / 16.0,  7.0 / 16.0, 13.0 / 16.0,  5.0 / 16.0
    );
    return bayer[idx] - 0.5;
}

vec3 ApplyPosterize(vec3 color, int levels, bool orderedDither, vec2 fragCoord, int pixelSize)
{
    float lvl = max(float(levels), 2.0);
    if (orderedDither)
    {
        vec2 ditherCoord = floor(fragCoord / max(float(pixelSize), 1.0));
        color += Bayer4x4(ditherCoord) / lvl;
    }
    return floor(clamp(color, 0.0, 1.0) * (lvl - 1.0) + 0.5) / (lvl - 1.0);
}

float ComputeDistanceFogFactor(float dist, int mode, float startDist, float endDist, float density)
{
    float fogFactor = 0.0;
    if (mode == 0)
    {
        fogFactor = (dist - startDist) / max(endDist - startDist, 0.0001);
    }
    else if (mode == 1)
    {
        float d = max(dist - startDist, 0.0);
        fogFactor = 1.0 - exp(-d * density);
    }
    else
    {
        float d = max(dist - startDist, 0.0);
        float dd = d * density;
        fogFactor = 1.0 - exp(-(dd * dd));
    }
    return clamp(fogFactor, 0.0, 1.0);
}

#endif
