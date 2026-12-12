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
#include "Common/Depth.glsl"
#include "Common/PostProcess.glsl"

layout(binding = 0) uniform sampler2D depthTexture;

uniform vec3 u_FogColor;
uniform float u_FogDensity;
uniform float u_FogStart;
uniform float u_FogEnd;
uniform int u_FogMode;

void main()
{
    float depth = texture(depthTexture, TexCoords).r;
    if (depth >= 0.99999)
    {
        FragColor = vec4(0.0);
        return;
    }

    vec3 viewPos = ReconstructViewPos(TexCoords, depth, invProjection);
    float fogFactor = ComputeDistanceFogFactor(length(viewPos), u_FogMode, u_FogStart, u_FogEnd, u_FogDensity);
    FragColor = vec4(u_FogColor, fogFactor);
}
