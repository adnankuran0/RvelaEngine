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
    float linearDepth = (depth < 0.999999) ? -ReconstructViewZ(depth, invProjection) : u_FogFar;

    if (linearDepth <= u_FogNear)
    {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float sliceNorm = clamp(log(min(linearDepth, u_FogFar) / u_FogNear) / log(u_FogFar / u_FogNear), 0.0, 1.0);
    FragColor = texture(u_IntegratedFog, vec3(TexCoords, sliceNorm));
}
