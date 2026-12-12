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

#include "Common/Camera.glsl"
#include "Common/Color.glsl"
#include "Common/Depth.glsl"
#include "Common/Dither.glsl"
#include "Common/Tonemapping.glsl"
#include "Common/PostProcess.glsl"

layout(binding = 0) uniform sampler2D screenTexture;
layout(binding = 1) uniform sampler2D bloomTexture;
layout(binding = 2) uniform sampler2D ssrTexture;
layout(binding = 3) uniform sampler2D depthTexture;
layout(binding = 4) uniform sampler2D lutTexture;
layout(binding = 5) uniform sampler2D lensFlareTexture;

layout(std430, binding = 0) readonly buffer AutoExposureBuffer
{
    float b_Exposure;
    float b_AvgLuminance;
    float b_TargetExposure;
    float b_Padding;
};

uniform bool u_AutoExposure;
uniform float bloomIntensity;
uniform float exposure;
uniform float brightness;
uniform float contrast;
uniform float saturation;
uniform float chromaticStrength;
uniform float vignetteIntensity;
uniform float vignetteSmoothness;

uniform bool u_LUTEnabled;
uniform float u_LUTIntensity;
uniform bool u_LensFlareEnabled;

uniform bool u_FogEnabled;
uniform vec3 u_FogColor;
uniform float u_FogDensity;
uniform float u_FogStart;
uniform float u_FogEnd;
uniform int u_FogMode;

void main()
{
    vec3 hdrColor = (abs(chromaticStrength) > 1e-5)
        ? ChromaticAberration(screenTexture, TexCoords, chromaticStrength)
        : texture(screenTexture, TexCoords).rgb;
    vec3 bloomColor = texture(bloomTexture, TexCoords).rgb;

    if (u_FogEnabled)
    {
        float depth = texture(depthTexture, TexCoords).r;
        if (depth < 0.99999)
        {
            vec3 viewPos = ReconstructViewPos(TexCoords, depth, invProjection);
            float fogFactor = ComputeDistanceFogFactor(length(viewPos), u_FogMode, u_FogStart, u_FogEnd, u_FogDensity);
            hdrColor = mix(hdrColor, u_FogColor, fogFactor);
        }
    }

    vec3 combined = hdrColor + bloomColor * bloomIntensity;
    if (u_LensFlareEnabled)
        combined += texture(lensFlareTexture, TexCoords).rgb;

    combined = SanitizeHDR(combined);

    float finalExposure = u_AutoExposure ? (exposure * b_Exposure) : exposure;
    vec3 mapped = ACESFilm(combined * finalExposure);
    mapped = LinearToSRGB(mapped);

    if (abs(brightness) > 1e-4 || abs(contrast - 1.0) > 1e-4 || abs(saturation - 1.0) > 1e-4)
        mapped = AdjustColor(mapped, brightness, contrast, saturation);

    if (u_LUTEnabled)
    {
        vec3 lutColor = SampleLUT(lutTexture, mapped);
        mapped = mix(mapped, lutColor, clamp(u_LUTIntensity, 0.0, 1.0));
    }

    if (vignetteIntensity > 0.001)
        mapped *= Vignette(TexCoords, vignetteIntensity, vignetteSmoothness);

    // Subtle 8-bit dithering to eliminate dark gradient banding
    mapped += (GetDitherThreshold(gl_FragCoord.xy) - 0.5) * (1.0 / 255.0);
    FragColor = vec4(clamp(mapped, 0.0, 1.0), 1.0);
}
