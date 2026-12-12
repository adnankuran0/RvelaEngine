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

void CreateOrthonormalBasis(vec3 n, out vec3 t, out vec3 b)
{
    t = normalize(cross(n, abs(n.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0)));
    b = cross(n, t);
}

vec3 CosineSampleHemisphere(float u1, float u2)
{
    float r = sqrt(u1);
    float phi = TWO_PI * u2;
    return vec3(r * cos(phi), r * sin(phi), sqrt(max(0.0, 1.0 - u1)));
}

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

    vec3 tangent, bitangent;
    CreateOrthonormalBasis(viewNormal, tangent, bitangent);

    float ign = fract(GetDitherThreshold(gl_FragCoord.xy) + u_TemporalNoiseOffset);

    vec3 accumulatedIndirect = vec3(0.0);
    float totalWeight = 0.0;

    const int NUM_RAYS = 4;
    int stepsPerRay = max(2, u_Steps / NUM_RAYS);
    float stepSize = u_Radius / float(stepsPerRay);
    float invRadius = 1.0 / max(u_Radius, 0.001);

    for (int r = 0; r < NUM_RAYS; ++r)
    {
        float u1 = fract(float(r) * 0.6180339887 + ign);
        float u2 = fract(float(r) * 0.7548776662 + ign * 1.6180339887);

        vec3 localDir = CosineSampleHemisphere(u1, u2);
        vec3 rayDir = normalize(tangent * localDir.x + bitangent * localDir.y + viewNormal * localDir.z);

        float jitter = fract(ign + float(r) * 0.25);
        vec3 rayStep = rayDir * stepSize;
        vec3 currentPos = viewPos + viewNormal * 0.03 + rayStep * (jitter * 0.8 + 0.2);

        for (int s = 0; s < stepsPerRay; ++s)
        {
            vec2 sampleUV;
            float ndcZ;
            if (!ProjectViewToUV(currentPos, projection, sampleUV, ndcZ))
                break;

            float sampleDepth = texture(gDepth, sampleUV).r;
            if (sampleDepth >= 0.999999)
            {
                currentPos += rayStep;
                continue;
            }

            float sceneDepth = -ReconstructViewZ(sampleDepth, invProjection);
            float depthDiff = (-currentPos.z) - sceneDepth;

            if (depthDiff > 0.01 && depthDiff < u_Thickness)
            {
                vec3 rawHitN = texture(gNormal, sampleUV).xyz;
                if (dot(rawHitN, rawHitN) > 1e-6 && dot(normalize(rawHitN), -rayDir) > 0.05)
                {
                    float edgeFade = ScreenEdgeFade(sampleUV, 0.08);
                    float hitDist = length(currentPos - viewPos);
                    float distAtten = clamp(1.0 - hitDist * invRadius, 0.0, 1.0);
                    distAtten *= distAtten;

                    float nDotL = max(0.0, dot(viewNormal, rayDir));
                    vec3 hitColor = clamp(texture(uScreenTexture, sampleUV).rgb, vec3(0.0), vec3(10.0));

                    accumulatedIndirect += hitColor * (nDotL * edgeFade * distAtten);
                    totalWeight += 1.0;
                    break;
                }
            }

            currentPos += rayStep;
        }
    }

    accumulatedIndirect = (totalWeight > 0.001)
        ? ((accumulatedIndirect * (1.0 / float(NUM_RAYS))) * u_Intensity)
        : vec3(0.0);

    FragColor = vec4(accumulatedIndirect, 1.0);
}
