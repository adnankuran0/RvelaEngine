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
layout(location = 0) out vec4 FragColor;

#include "Common/Camera.glsl"
#include "Common/Constants.glsl"
#include "Common/Depth.glsl"
#include "Common/Shadows.glsl"
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D gDepth;
layout(binding = 1) uniform sampler2DArray u_DirectionalShadowMap;

uniform float u_FogDensity;
uniform float u_Extinction;
uniform float u_Anisotropy;
uniform float u_MaxDistance;
uniform float u_HeightFalloff;
uniform float u_BaseHeight;
uniform float u_Intensity;
uniform float u_AmbientIntensity;
uniform vec3 u_FogColor;
uniform int u_StepCount;
uniform float u_TemporalNoiseOffset;

float HenyeyGreenstein(float cosTheta, float g)
{
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * cosTheta, 0.0001);
    return (1.0 - g2) / (4.0 * PI * denom * sqrt(denom));
}

float GetFogDensity(vec3 pos)
{
    float height = pos.y - u_BaseHeight;
    return u_FogDensity * exp(-max(height, 0.0) * u_HeightFalloff);
}

void main()
{
    float depth = texture(gDepth, TexCoords).r;

    vec3 viewFar = ReconstructViewPos(TexCoords, 1.0, invProjection);
    vec3 worldFar = (invView * vec4(viewFar, 1.0)).xyz;
    vec3 rayDir = normalize(worldFar - camPos);

    float rayLength = u_MaxDistance;
    if (depth < 0.999999)
    {
        vec3 viewPos = ReconstructViewPos(TexCoords, depth, invProjection);
        vec3 surfaceWorldPos = (invView * vec4(viewPos, 1.0)).xyz;
        rayLength = min(length(surfaceWorldPos - camPos), u_MaxDistance);
    }

    if (rayLength <= 0.001)
    {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    int steps = clamp(u_StepCount, 4, 64);
    float stepSize = rayLength / float(steps);
    float dither = fract(GetDitherThreshold(gl_FragCoord.xy) + u_TemporalNoiseOffset);

    vec3 accumScattering = vec3(0.0);
    float transmittance = 1.0;

    bool dirLit = (hasDirectionalLight == 1);
    bool dirShadows = dirLit && (directionalLight.direction.w > 0.5);
    vec3 lightDir = dirLit ? normalize(directionalLight.direction.xyz) : vec3(0.0, -1.0, 0.0);
    float phase = HenyeyGreenstein(dot(rayDir, -lightDir), u_Anisotropy);

    vec3 sunColor = dirLit ? (directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.w) : vec3(0.0);
    vec3 ambientLight = u_FogColor * u_AmbientIntensity;

    // Linear view-space depth along ray: -((view * vec4(camPos + rayDir * t, 1.0)).z)
    float viewZOrigin = -(view[0][2] * camPos.x + view[1][2] * camPos.y + view[2][2] * camPos.z + view[3][2]);
    float viewZDir = -(view[0][2] * rayDir.x + view[1][2] * rayDir.y + view[2][2] * rayDir.z);

    for (int i = 0; i < steps; ++i)
    {
        float t = (float(i) + dither) * stepSize;
        if (t >= rayLength) break;

        vec3 samplePos = camPos + rayDir * t;
        float density = GetFogDensity(samplePos);

        if (density > 0.00001)
        {
            float shadow = 0.0;
            if (dirShadows)
            {
                float sampleViewDepth = viewZOrigin + viewZDir * t;
                shadow = calculateDirectionalShadow(u_DirectionalShadowMap, samplePos, vec3(0.0), -lightDir, sampleViewDepth, 0.001, 0.0, 0.0);
            }

            vec3 stepLight = sunColor * ((1.0 - shadow) * phase) + ambientLight;
            float stepExtinction = density * (u_Extinction + 0.0001);
            vec3 stepScattering = density * stepLight * u_FogColor;

            float stepTransmittance = exp(-stepExtinction * stepSize);
            vec3 integScattering = (stepScattering - stepScattering * stepTransmittance) / stepExtinction;

            accumScattering += transmittance * integScattering;
            transmittance *= stepTransmittance;

            if (transmittance < 0.005)
                break;
        }
    }

    FragColor = vec4(accumScattering * u_Intensity, transmittance);
}
