#ifndef COLOR_GLSL
#define COLOR_GLSL

float Luminance(vec3 color)
{
    return dot(color, vec3(0.2126, 0.7152, 0.0722));
}

vec3 SanitizeHDR(vec3 color)
{
    bvec3 bad = bvec3(isnan(color.r) || isinf(color.r),
                      isnan(color.g) || isinf(color.g),
                      isnan(color.b) || isinf(color.b));
    return max(mix(color, vec3(0.0), bad), vec3(0.0));
}

float SanitizeFloat(float v)
{
    return (isnan(v) || isinf(v)) ? 0.0 : v;
}

#endif