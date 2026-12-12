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

layout(location = 0) out float FragColor;
in vec2 TexCoords;

#include "Common/Camera.glsl"
#include "Common/Depth.glsl"
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D gDepth;
layout(binding = 1) uniform sampler2D gNormal;

uniform vec3 u_LightDir;
uniform float u_Distance;
uniform float u_Thickness;
uniform float u_Bias;
uniform float u_Intensity;
uniform int u_Steps;

void main()
{
    float depth = texture(gDepth, TexCoords).r;
    if (depth >= 0.999999)
    {
        FragColor = 0.0;
        return;
    }

    vec3 viewNormal = texture(gNormal, TexCoords).xyz;
    if (dot(viewNormal, viewNormal) < 0.001)
    {
        FragColor = 0.0;
        return;
    }
    viewNormal = normalize(viewNormal);

    vec3 L = normalize(u_LightDir);
    float NdotL = dot(viewNormal, L);
    if (NdotL <= 0.0)
    {
        FragColor = 0.0;
        return;
    }

    vec3 viewPos = ReconstructViewPos(TexCoords, depth, invProjection);
    float angleFactor = clamp(NdotL * 5.0, 0.0, 1.0);

    int steps = max(u_Steps, 4);
    float invSteps = 1.0 / float(steps);
    float stepSize = u_Distance * invSteps;
    float invThickness = 1.0 / max(u_Thickness, 1e-5);
    float ign = GetDitherThreshold(gl_FragCoord.xy);

    vec3 rayStep = L * stepSize;
    vec3 rayPos = viewPos + viewNormal * u_Bias + L * (u_Bias * 0.5) + rayStep * ign;

    float occlusion = 0.0;

    for (int i = 0; i < steps; ++i)
    {
        rayPos += rayStep;

        vec2 sampleUV;
        float ndcZ;
        if (!ProjectViewToUV(rayPos, projection, sampleUV, ndcZ))
            break;

        float sampleDepth = texture(gDepth, sampleUV).r;
        if (sampleDepth >= 0.999999)
            continue;

        float sceneDepth = -ReconstructViewZ(sampleDepth, invProjection);
        float depthDiff = (-rayPos.z) - sceneDepth;

        if (depthDiff > 0.0 && depthDiff < u_Thickness)
        {
            float distFade = 1.0 - (float(i) + ign) * invSteps;
            float thickFade = 1.0 - depthDiff * invThickness;
            float edgeFade = clamp(min(min(sampleUV.x, 1.0 - sampleUV.x), min(sampleUV.y, 1.0 - sampleUV.y)) * 20.0, 0.0, 1.0);

            occlusion = max(occlusion, distFade * thickFade * edgeFade);
            if (occlusion >= 1.0)
                break;
        }
    }

    FragColor = clamp(occlusion * u_Intensity * angleFactor, 0.0, 1.0);
}
