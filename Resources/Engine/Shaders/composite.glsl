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

uniform int u_TonemapMode;
uniform float u_Gamma;
uniform bool u_Dithering;

uniform bool u_AutoExposure;
uniform float bloomIntensity;
uniform float exposure;
uniform float u_Temperature;
uniform float u_Tint;
uniform vec3 u_ColorFilter;
uniform float u_HueShift;
uniform float brightness;
uniform float contrast;
uniform float saturation;

uniform bool u_ChromaticAberrationEnabled;
uniform float chromaticStrength;
uniform bool u_VignetteEnabled;
uniform vec3 u_VignetteColor;
uniform float vignetteIntensity;
uniform float vignetteSmoothness;
uniform float u_VignetteRoundness;

uniform bool u_FilmGrainEnabled;
uniform float u_FilmGrainIntensity;
uniform float u_FilmGrainResponse;
uniform float u_Time;

uniform bool u_SharpenEnabled;
uniform float u_SharpenIntensity;

uniform bool u_PixelizeEnabled;
uniform int u_PixelizeScale;
uniform bool u_PosterizeEnabled;
uniform int u_PosterizeLevels;
uniform bool u_OrderedDithering;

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
    vec2 sampleUV = u_PixelizeEnabled ? ApplyPixelizeUV(TexCoords, windowSize, u_PixelizeScale) : TexCoords;

    vec3 hdrColor = (u_ChromaticAberrationEnabled && abs(chromaticStrength) > 1e-5)
        ? ChromaticAberration(screenTexture, sampleUV, chromaticStrength)
        : texture(screenTexture, sampleUV).rgb;
    hdrColor = SanitizeHDR(hdrColor);

    if (u_SharpenEnabled && u_SharpenIntensity > 1e-4)
        hdrColor = ApplySharpen(screenTexture, sampleUV, hdrColor, u_SharpenIntensity);

    vec3 bloomColor = texture(bloomTexture, sampleUV).rgb;

    if (u_FogEnabled)
    {
        float depth = texture(depthTexture, sampleUV).r;
        if (depth < 0.99999)
        {
            vec3 viewPos = ReconstructViewPos(sampleUV, depth, invProjection);
            float fogFactor = ComputeDistanceFogFactor(length(viewPos), u_FogMode, u_FogStart, u_FogEnd, u_FogDensity);
            hdrColor = mix(hdrColor, u_FogColor, fogFactor);
        }
    }

    vec3 combined = hdrColor + bloomColor * bloomIntensity;
    if (u_LensFlareEnabled)
        combined += texture(lensFlareTexture, sampleUV).rgb;

    combined = SanitizeHDR(combined);

    float finalExposure = u_AutoExposure ? (exposure * b_Exposure) : exposure;
    combined *= finalExposure;

    if (abs(u_Temperature) > 1e-4 || abs(u_Tint) > 1e-4)
        combined = ApplyWhiteBalance(combined, u_Temperature, u_Tint);

    combined *= max(u_ColorFilter, vec3(0.0));

    vec3 mapped = ApplyTonemap(combined, u_TonemapMode);
    mapped = LinearToGamma(mapped, u_Gamma);

    if (abs(u_HueShift) > 1e-3)
        mapped = ApplyHueShift(mapped, u_HueShift);

    if (abs(brightness) > 1e-4 || abs(contrast - 1.0) > 1e-4 || abs(saturation - 1.0) > 1e-4)
        mapped = AdjustColor(mapped, brightness, contrast, saturation);

    if (u_LUTEnabled)
    {
        vec3 lutColor = SampleLUT(lutTexture, mapped);
        mapped = mix(mapped, lutColor, clamp(u_LUTIntensity, 0.0, 1.0));
    }

    if (u_VignetteEnabled && vignetteIntensity > 0.001)
        mapped = ApplyVignette(mapped, TexCoords, u_VignetteColor, vignetteIntensity, vignetteSmoothness, u_VignetteRoundness);

    if (u_FilmGrainEnabled && u_FilmGrainIntensity > 1e-4)
        mapped = ApplyFilmGrain(mapped, gl_FragCoord.xy, u_FilmGrainIntensity, u_FilmGrainResponse, u_Time);

    if (u_PosterizeEnabled)
        mapped = ApplyPosterize(mapped, u_PosterizeLevels, u_OrderedDithering, gl_FragCoord.xy, u_PixelizeEnabled ? u_PixelizeScale : 1);

    if (u_Dithering)
        mapped += (GetDitherThreshold(gl_FragCoord.xy) - 0.5) * (1.0 / 255.0);

    FragColor = vec4(clamp(mapped, 0.0, 1.0), 1.0);
}
