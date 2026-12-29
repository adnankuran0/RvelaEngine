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
#include "Common/Depth.glsl"

layout(binding = 0) uniform sampler3D u_IntegratedFog;
layout(binding = 1) uniform sampler2D gDepth;

uniform float u_FogNear;
uniform float u_FogFar;

void main()
{
    float depth = texture(gDepth, TexCoords).r;
    bool isSky = (depth >= 0.999999);
    float linearDepth = isSky ? u_FogFar : -ReconstructViewZ(depth, invProjection);

    if (linearDepth <= u_FogNear)
    {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float gridZ = float(textureSize(u_IntegratedFog, 0).z);
    float halfTexel = 0.5 / gridZ;
    float maxCoord = (gridZ - 0.5) / gridZ;

    if (isSky)
    {
        FragColor = texture(u_IntegratedFog, vec3(TexCoords, maxCoord));
        return;
    }

    // Offset back so opaque walls don't sample froxels whose jittered depth pokes outside into sunlight
    float sliceNorm = clamp(log(min(linearDepth, u_FogFar) / u_FogNear) / log(u_FogFar / u_FogNear), 0.0, 1.0);
    float sliceF = sliceNorm * gridZ;
    float pulledSlice = max(sliceF - 1.5, 0.0);
    float sampleCoord = clamp((pulledSlice + 0.5) / gridZ, halfTexel, maxCoord);

    vec4 fog = texture(u_IntegratedFog, vec3(TexCoords, sampleCoord));
    float nearFade = smoothstep(0.0, 1.5, sliceF);
    FragColor = mix(vec4(0.0, 0.0, 0.0, 1.0), fog, nearFade);
}
