#ifndef TEMPORAL_GLSL
#define TEMPORAL_GLSL

#include "Color.glsl"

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

vec3 ClipAABB(vec3 aabbMin, vec3 aabbMax, vec3 history)
{
    vec3 pClip = 0.5 * (aabbMax + aabbMin);
    vec3 eClip = 0.5 * (aabbMax - aabbMin) + 1e-5;

    vec3 vClip = history - pClip;
    vec3 aUnit = abs(vClip / eClip);
    float maxUnit = max(aUnit.x, max(aUnit.y, aUnit.z));

    return (maxUnit > 1.0) ? (pClip + vClip / maxUnit) : history;
}

float TemporalSpeed(vec4 surface, ivec2 resolution)
{
    return max(length(surface.xy * vec2(resolution)), surface.z);
}

float IsolatedSample(float center, float mean, float secondMoment)
{
    float neighborMean = (4.0 * mean - center) / 3.0;
    float neighborMoment = (4.0 * secondMoment - center * center) / 3.0;
    float deviation = sqrt(max(neighborMoment - neighborMean * neighborMean, 0.0));
    return smoothstep(0.035, 0.16, abs(center - neighborMean) - 2.0 * deviation);
}

float TemporalMismatch(vec3 current, vec3 history)
{
    float scale = 0.05 + max(current.x, history.x);
    return smoothstep(0.12, 0.65, length(current - history) / scale);
}

float TemporalResponse(float speed, float mismatch)
{
    return mix(smoothstep(0.02, 0.65, speed), smoothstep(0.02, 0.22, speed), mismatch);
}

#endif
