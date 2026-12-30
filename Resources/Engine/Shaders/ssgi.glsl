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

in vec2 TexCoords;
out vec4 FragColor;

#include "Common/Camera.glsl"
#include "Common/Constants.glsl"
#include "Common/Color.glsl"
#include "Common/Depth.glsl"
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D gDepth;
layout(binding = 1) uniform sampler2D gNormal;
layout(binding = 2) uniform sampler2D uScreenTexture;

uniform float u_Radius = 3.0;
uniform float u_Intensity = 1.0;
uniform int u_Steps = 16;
uniform float u_Thickness = 0.5;
uniform float u_TemporalNoiseOffset = 0.0;
uniform vec2 u_ScreenSize = vec2(1920.0, 1080.0);
uniform float u_MaxMip = 5.0;

void main()
{
    vec2 uv = TexCoords;
    float depth = texture(gDepth, uv).r;
    if (depth >= 0.999999)
    {
        FragColor = vec4(0.0);
        return;
    }

    vec3 rawNormal = texture(gNormal, uv).xyz;
    if (dot(rawNormal, rawNormal) < 1e-6)
    {
        FragColor = vec4(0.0);
        return;
    }

    vec3 viewPos = ReconstructViewPos(uv, depth, invProjection);
    vec3 viewNormal = normalize(rawNormal);
    vec3 originPos = viewPos + viewNormal * 0.02;
    vec3 viewDir = normalize(-originPos);

    float invRadius = 1.0 / max(u_Radius, 0.001);
    float screenRadiusPx = clamp(
        (u_Radius * projection[1][1] * 0.5 * u_ScreenSize.y) / max(-viewPos.z, 0.1),
        8.0,
        u_ScreenSize.y * 0.45
    );

    float ign = fract(GetDitherThreshold(gl_FragCoord.xy) + u_TemporalNoiseOffset);
    // Rotate the noise lookup and advance it at a different rate so the
    // radial samples don't trace arcs as the slice direction changes.
    float radialSeed = GetDitherThreshold(vec2(-gl_FragCoord.y, gl_FragCoord.x));

    const int NUM_SLICES = 2;
    int stepsPerDir = clamp(u_Steps / 4, 3, 8);

    vec3 accumulatedIndirect = vec3(0.0);

    for (int slice = 0; slice < NUM_SLICES; ++slice)
    {
        float angle = (float(slice) + ign) * (PI / float(NUM_SLICES));
        vec2 sliceDir = vec2(cos(angle), sin(angle));

        for (int d = 0; d < 2; ++d)
        {
            vec2 dir = (d == 0) ? sliceDir : -sliceDir;
            float maxHorizon = -1.0;
            float jitter = fract(radialSeed + float(slice) * 0.25 + float(d) * 0.5
                                 + u_TemporalNoiseOffset * 2.0);

            for (int s = 0; s < stepsPerDir; ++s)
            {
                float t = (float(s) + jitter) / float(stepsPerDir);
                float stepPx = max(1.5, pow(t, 1.5) * screenRadiusPx);

                vec2 sampleUV = uv + dir * (stepPx / u_ScreenSize);
                if (any(lessThan(sampleUV, vec2(0.0))) || any(greaterThan(sampleUV, vec2(1.0))))
                    break;

                float sampleDepth = texture(gDepth, sampleUV).r;
                if (sampleDepth >= 0.999999)
                    continue;

                vec3 samplePos = ReconstructViewPos(sampleUV, sampleDepth, invProjection);
                vec3 delta = samplePos - originPos;
                float dist = length(delta);

                if (dist < 0.01 || dist > u_Radius)
                    continue;

                vec3 sampleDir = delta / dist;
                float horizon = dot(sampleDir, viewDir);

                if (horizon > maxHorizon)
                {
                    float horizonDelta = clamp(horizon - max(maxHorizon, -0.5), 0.0, 1.0);
                    float thicknessAtten = clamp(1.0 - dist * invRadius, 0.0, 1.0);
                    maxHorizon = mix(maxHorizon, horizon, max(0.35, thicknessAtten));

                    float nDotL = max(0.0, dot(viewNormal, sampleDir));
                    if (nDotL <= 0.0)
                        continue;

                    vec3 rawSampleN = texture(gNormal, sampleUV).xyz;
                    if (dot(rawSampleN, rawSampleN) < 1e-6)
                        continue;

                    float emitterFacing = smoothstep(-0.2, 0.25, dot(normalize(rawSampleN), -sampleDir));
                    if (emitterFacing <= 0.0)
                        continue;

                    float normDist = dist * invRadius;
                    float distAtten = clamp(1.0 - normDist * normDist, 0.0, 1.0);
                    float edgeFade = ScreenEdgeFade(sampleUV, 0.06);

                    float mip = clamp(log2(max(1.0, stepPx * 0.5)) - 1.0, 0.0, u_MaxMip);
                    vec3 radiance = SanitizeHDR(textureLod(uScreenTexture, sampleUV, mip).rgb);
                    float lum = Luminance(radiance);
                    if (lum > 16.0)
                        radiance *= (16.0 / lum);

                    accumulatedIndirect += radiance * (nDotL * emitterFacing * horizonDelta * distAtten * edgeFade);
                }
            }
        }
    }

    accumulatedIndirect *= (PI / 2.2) / (float(NUM_SLICES) * 2.0) * u_Intensity;

    FragColor = vec4(accumulatedIndirect, 1.0);
}
