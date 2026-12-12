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

#include "Common/Depth.glsl"
#include "Common/Dither.glsl"

out vec4 FragColor;
in vec2 TexCoords;

layout(binding = 0) uniform sampler2D u_ScreenTexture;
layout(binding = 1) uniform sampler2D u_DepthTexture;
layout(binding = 2) uniform sampler2D u_VelocityTexture;

uniform vec2 u_TexelSize;
uniform float u_Intensity;
uniform int u_Samples;
uniform float u_MaxVelocity;
uniform float u_NearPlane;
uniform float u_FarPlane;

void main()
{
    float centerDepth = texture(u_DepthTexture, TexCoords).r;
    bool isSky = (centerDepth >= 0.99999);

    vec2 velocity = texture(u_VelocityTexture, TexCoords).rg;
    float maxSpeedSq = dot(velocity, velocity);
    vec2 dilateStep = u_TexelSize * 2.0;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            if (x == 0 && y == 0) continue;
            vec2 v = texture(u_VelocityTexture, TexCoords + vec2(float(x), float(y)) * dilateStep).rg;
            float sSq = dot(v, v);
            if (sSq > maxSpeedSq)
            {
                maxSpeedSq = sSq;
                velocity = v;
            }
        }
    }

    velocity *= u_Intensity;
    if (isSky)
        velocity *= 0.5;

    float speed = length(velocity);
    if (speed < 0.0002)
    {
        FragColor = texture(u_ScreenTexture, TexCoords);
        return;
    }

    float maxVel = max(u_MaxVelocity, 0.001);
    float compressedSpeed = maxVel * (1.0 - exp(-speed / maxVel));
    velocity = (velocity / speed) * compressedSpeed;

    float centerLinearDepth = LinearizeDepth(centerDepth, u_NearPlane, u_FarPlane);
    float jitter = GetDitherThreshold(gl_FragCoord.xy);
    int sampleCount = clamp(u_Samples, 4, 32);
    float invSampleCount = 1.0 / float(sampleCount);
    float depthSoftness = max(centerLinearDepth * 0.15, 0.1);
    float velSoftness = speed * 0.5 + 1e-4;

    vec4 totalColor = texture(u_ScreenTexture, TexCoords);
    float totalWeight = 1.0;

    for (int i = 0; i < sampleCount; ++i)
    {
        float t = (float(i) + jitter) * invSampleCount - 0.5;
        vec2 sampleUV = clamp(TexCoords + velocity * t, vec2(0.001), vec2(0.999));
        float weight = 1.0 - abs(t);

        if (!isSky)
        {
            float sampleDepth = texture(u_DepthTexture, sampleUV).r;
            float sampleLinearDepth = LinearizeDepth(sampleDepth, u_NearPlane, u_FarPlane);
            float fgWeight = smoothstep(0.0, depthSoftness, centerLinearDepth - sampleLinearDepth);
            float sampleSpeed = length(texture(u_VelocityTexture, sampleUV).rg * u_Intensity);
            float velMatch = smoothstep(0.0, velSoftness, sampleSpeed);
            weight *= mix(1.0, max(velMatch, 0.15), fgWeight);
        }

        totalColor += texture(u_ScreenTexture, sampleUV) * weight;
        totalWeight += weight;
    }

    FragColor = totalColor / max(totalWeight, 0.0001);
}
