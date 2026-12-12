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

out vec4 FragColor;
in vec2 TexCoords;

#include "Common/LensFlareData.glsl"

layout(binding = 0) uniform sampler2D u_DirtTexture;

layout(std430, binding = 0) readonly buffer FlareLightBuffer
{
    FlareLightData b_Lights[];
};

layout(std430, binding = 1) readonly buffer FlareVisibilityBuffer
{
    FlareVisibilityData b_Vis[];
};

uniform uint u_LightCount;
uniform float u_AspectRatio;
uniform float u_Intensity;
uniform float u_StarburstIntensity;
uniform float u_GhostIntensity;
uniform int u_GhostCount;
uniform float u_GhostSpacing;
uniform float u_HaloIntensity;
uniform float u_HaloRadius;
uniform float u_AnamorphicIntensity;
uniform float u_ChromaticDispersion;
uniform bool u_DirtEnabled;
uniform float u_DirtIntensity;

const vec2 HEX_DIR = vec2(0.5, 0.8660254);

float Hash11(float p)
{
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}

float HexDistance(vec2 p)
{
    p = abs(p);
    return max(dot(p, HEX_DIR), p.x);
}

float GhostShape(vec2 uv, vec2 pos, float radius, vec2 aspect)
{
    vec2 d = (uv - pos) * aspect;
    float radialSq = dot(d, d);
    if (radialSq > radius * radius * 1.44)
        return 0.0;

    float hex = HexDistance(d);
    float radial = sqrt(radialSq);
    float shape = mix(radial, hex, 0.65);

    float disc = smoothstep(radius, radius * 0.55, shape);
    float ring = smoothstep(radius, radius * 0.85, shape) * smoothstep(radius * 0.65, radius * 0.92, shape);
    return disc * 0.45 + ring * 0.75;
}

vec3 EvaluateHalo(vec2 uv, vec2 lightUV, vec2 aspect, float scale)
{
    vec2 haloCenter = mix(lightUV, vec2(0.5), 0.65);
    float d = length((uv - haloCenter) * aspect);
    float r = u_HaloRadius * scale;
    float width = 0.065 * scale;

    float disp = u_ChromaticDispersion * 0.6;
    float haloR = smoothstep(width, 0.0, abs(d - (r + disp)));
    float haloG = smoothstep(width, 0.0, abs(d - r));
    float haloB = smoothstep(width, 0.0, abs(d - (r - disp)));

    float offCenter = smoothstep(0.02, 0.35, length(lightUV - vec2(0.5)));
    return vec3(haloR, haloG, haloB) * offCenter * 0.35;
}

void main()
{
    if (u_LightCount == 0u)
    {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec2 aspect = vec2(max(u_AspectRatio, 0.001), 1.0);
    vec3 totalFlare = vec3(0.0);

    for (uint i = 0u; i < u_LightCount; ++i)
    {
        FlareLightData light = b_Lights[i];
        float vis = b_Vis[light.slotIndex].visibility * light.edgeFade;
        if (vis <= 0.001)
            continue;

        float scale = max(light.scale, 0.05);
        float invScale = 1.0 / scale;
        vec2 lightVec = (TexCoords - light.uv) * aspect;
        float dist = length(lightVec);

        vec3 flare = vec3(0.0);

        if (u_StarburstIntensity > 0.001)
        {
            float scaledDist = dist * invScale;
            float core = exp(-scaledDist * 26.0) * 0.75 + exp(-scaledDist * 10.0) * 0.14;
            float angle = atan(lightVec.y, lightVec.x);
            float rot = dot(light.uv - vec2(0.5), vec2(1.0, 0.7)) * 1.2;
            float c3 = abs(cos((angle + rot) * 3.0));
            float c3_2 = c3 * c3;
            float c3_4 = c3_2 * c3_2;
            float spikes6 = c3_4 * c3_4 * c3_2;

            float c6 = abs(cos((angle + rot) * 6.0));
            float c6_2 = c6 * c6;
            float c6_4 = c6_2 * c6_2;
            float c6_8 = c6_4 * c6_4;
            float spikes12 = c6_8 * c6_8 * c6_4 * c6_2;

            float rayFalloff = exp(-scaledDist * 14.0) * smoothstep(0.45 * scale, 0.04 * scale, dist);
            float rays = (spikes6 * 0.60 + spikes12 * 0.30) * rayFalloff * 0.55;
            flare += light.color * (core + rays) * u_StarburstIntensity;
        }

        if (u_AnamorphicIntensity > 0.001)
        {
            float vFalloff = exp(-abs(lightVec.y) * 95.0 * invScale);
            float hFalloff = exp(-abs(lightVec.x) * 2.6 * invScale);
            vec3 streakTint = mix(light.color, light.color * vec3(0.55, 0.8, 1.25), 0.55);
            flare += streakTint * (vFalloff * hFalloff) * u_AnamorphicIntensity;
        }

        if (u_GhostIntensity > 0.001 && u_GhostCount > 0)
        {
            vec2 ghostDir = vec2(0.5) - light.uv;
            vec3 ghostAccum = vec3(0.0);

            for (int g = 1; g <= u_GhostCount; ++g)
            {
                float fg = float(g);
                float h1 = Hash11(fg * 13.7 + 1.3);
                float h2 = Hash11(fg * 29.1 + 7.9);
                float h3 = Hash11(fg * 47.3 + 3.1);

                float stepOffset = fg * u_GhostSpacing * 2.0 + (h1 - 0.5) * 0.12;
                vec2 ghostPos = light.uv + ghostDir * stepOffset;
                float radius = (0.035 + h2 * 0.085) * scale;

                vec2 dispVec = ghostDir * u_ChromaticDispersion * (0.5 + fg * 0.15);
                float maxReach = radius * 1.2 + length(dispVec * aspect);
                vec2 centerDelta = (TexCoords - ghostPos) * aspect;
                if (dot(centerDelta, centerDelta) > maxReach * maxReach)
                    continue;

                float gR = GhostShape(TexCoords, ghostPos + dispVec, radius, aspect);
                float gG = GhostShape(TexCoords, ghostPos, radius, aspect);
                float gB = GhostShape(TexCoords, ghostPos - dispVec, radius, aspect);

                vec3 ghostTint = mix(vec3(1.0), vec3(0.6 + 0.4 * h1, 0.7 + 0.3 * h2, 0.8 + 0.4 * h3), 0.65);
                float centerFade = smoothstep(0.8, 0.05, length(ghostPos - vec2(0.5)));
                ghostAccum += vec3(gR, gG, gB) * ghostTint * centerFade * (0.28 * inversesqrt(fg));
            }

            flare += light.color * ghostAccum * u_GhostIntensity;
        }

        if (u_HaloIntensity > 0.001)
            flare += light.color * EvaluateHalo(TexCoords, light.uv, aspect, scale) * u_HaloIntensity;

        totalFlare += flare * vis;
    }

    if (u_DirtEnabled)
    {
        vec3 dirt = texture(u_DirtTexture, TexCoords).rgb;
        totalFlare *= (vec3(1.0) + dirt * u_DirtIntensity);
    }

    FragColor = vec4(totalFlare * u_Intensity, 1.0);
}
