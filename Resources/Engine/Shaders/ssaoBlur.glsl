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

layout(binding = 0) uniform sampler2D u_RawSSAO;
layout(binding = 1) uniform sampler2D gDepth;
layout(binding = 2) uniform sampler2D gNormal;

uniform vec2 u_TexelSize;

void main()
{
    float centerDepth = texture(gDepth, TexCoords).r;
    if (centerDepth >= 0.999999)
    {
        FragColor = 1.0;
        return;
    }

    float centerAO = texture(u_RawSSAO, TexCoords).r;
    float centerZ = ReconstructViewZ(centerDepth, invProjection);
    float invDepthTolerance = 1.0 / max(0.10, abs(centerZ) * 0.05);

    vec3 rawCenterN = texture(gNormal, TexCoords).xyz;
    bool hasCenterN = dot(rawCenterN, rawCenterN) > 1e-6;
    vec3 centerNormal = hasCenterN ? normalize(rawCenterN) : vec3(0.0, 0.0, 1.0);

    float totalAO = centerAO * 1.5;
    float totalWeight = 1.5;

    vec2 blurStep = u_TexelSize * 1.5;

    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            if (x == 0 && y == 0) continue;

            vec2 offsetUV = TexCoords + vec2(float(x), float(y)) * blurStep;
            if (offsetUV.x < 0.0 || offsetUV.x > 1.0 || offsetUV.y < 0.0 || offsetUV.y > 1.0)
                continue;

            float sampleDepth = texture(gDepth, offsetUV).r;
            if (sampleDepth >= 0.999999)
                continue;

            float sampleZ = ReconstructViewZ(sampleDepth, invProjection);
            float depthWeight = exp(-abs(centerZ - sampleZ) * invDepthTolerance);
            if (depthWeight < 0.02)
                continue;

            float spatialWeight = (x == 0 || y == 0) ? 0.60653066 : 0.36787944;

            float normalWeight = 1.0;
            if (hasCenterN && (x == 0 || y == 0))
            {
                vec3 rawSampleN = texture(gNormal, offsetUV).xyz;
                if (dot(rawSampleN, rawSampleN) > 1e-6)
                {
                    float ndot = max(0.0, dot(centerNormal, normalize(rawSampleN)));
                    normalWeight = ndot * ndot;
                }
            }

            float weight = spatialWeight * depthWeight * normalWeight;
            totalAO += texture(u_RawSSAO, offsetUV).r * weight;
            totalWeight += weight;
        }
    }

    FragColor = (totalWeight > 0.0001) ? (totalAO / totalWeight) : centerAO;
}
