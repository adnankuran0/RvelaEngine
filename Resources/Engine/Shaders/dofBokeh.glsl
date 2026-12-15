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

layout(location = 0) out vec4 OutFarBokeh;
layout(location = 1) out vec4 OutNearBokeh;

in vec2 TexCoords;

layout(binding = 0) uniform sampler2D u_FarTexture;
layout(binding = 1) uniform sampler2D u_NearTexture;
layout(binding = 2) uniform sampler2D u_DilatedNearCoCTexture;

uniform vec2 u_TexelSize;
uniform float u_MaxBlurRadius;

const int SAMPLE_COUNT = 32;
const float GOLDEN_ANGLE = 2.39996323;

void main()
{
    float halfMaxRadius = max(u_MaxBlurRadius * 0.5, 0.0);

    vec4 centerFar = texture(u_FarTexture, TexCoords);
    float centerFarCoC = centerFar.a;
    float dilatedNearCoC = texture(u_DilatedNearCoCTexture, TexCoords).r;

    // Far-field bokeh gather
    if (centerFarCoC > 0.01 && halfMaxRadius > 0.01)
    {
        vec3 farColor = centerFar.rgb * 0.5;
        float farWeight = 0.5;
        vec2 farRadiusUV = u_TexelSize * (centerFarCoC * halfMaxRadius);

        for (int i = 0; i < SAMPLE_COUNT; ++i)
        {
            float r = sqrt((float(i) + 0.5) / float(SAMPLE_COUNT));
            float theta = float(i) * GOLDEN_ANGLE;
            vec2 offset = vec2(cos(theta), sin(theta)) * (r * farRadiusUV);
            vec2 sampleUV = clamp(TexCoords + offset, vec2(0.0005), vec2(0.9995));

            vec4 s = texture(u_FarTexture, sampleUV);
            float sampleCoC = s.a;

            // Prevent sharp foreground/in-focus pixels from bleeding into far bokeh
            float bgWeight = smoothstep(0.02, 0.25, sampleCoC);
            if (sampleCoC < centerFarCoC)
            {
                bgWeight *= clamp(sampleCoC / max(centerFarCoC, 1e-4), 0.0, 1.0);
            }

            farColor += s.rgb * bgWeight;
            farWeight += bgWeight;
        }

        OutFarBokeh = vec4(farColor / max(farWeight, 1e-5), centerFarCoC);
    }
    else
    {
        OutFarBokeh = vec4(centerFar.rgb, centerFarCoC);
    }

    // Near-field bokeh gather (premultiplied color.rgb, coverage.a)
    if (dilatedNearCoC > 0.01 && halfMaxRadius > 0.01)
    {
        vec4 nearAccum = vec4(0.0);
        vec2 nearRadiusUV = u_TexelSize * (dilatedNearCoC * halfMaxRadius);

        for (int i = 0; i < SAMPLE_COUNT; ++i)
        {
            float r = sqrt((float(i) + 0.5) / float(SAMPLE_COUNT));
            float theta = float(i) * GOLDEN_ANGLE;
            vec2 offset = vec2(cos(theta), sin(theta)) * (r * nearRadiusUV);
            vec2 sampleUV = clamp(TexCoords + offset, vec2(0.0005), vec2(0.9995));

            nearAccum += texture(u_NearTexture, sampleUV);
        }

        nearAccum /= float(SAMPLE_COUNT);
        vec3 nearColor = (nearAccum.a > 1e-4) ? (nearAccum.rgb / nearAccum.a) : vec3(0.0);
        float nearAlpha = clamp(nearAccum.a * 1.4, 0.0, 1.0) * smoothstep(0.0, 0.25, dilatedNearCoC);
        OutNearBokeh = vec4(nearColor, nearAlpha);
    }
    else
    {
        OutNearBokeh = vec4(0.0);
    }
}
