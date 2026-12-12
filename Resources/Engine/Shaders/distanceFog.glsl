#shader vertex
#version 460 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main()
{
    TexCoords = aTexCoords;
    gl_Position = vec4(aPos, 0.0, 1.0);
}

#shader fragment
#version 460 core
out vec4 FragColor;
in vec2 TexCoords;

#include "Common/Camera.glsl"
#include "Common/Depth.glsl"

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
    float dist = length(viewPos);

    float fogFactor = 0.0;
    if (u_FogMode == 0)
    {
        fogFactor = (dist - u_FogStart) / max(u_FogEnd - u_FogStart, 0.001);
    }
    else if (u_FogMode == 1)
    {
        float d = max(dist - u_FogStart, 0.0);
        fogFactor = 1.0 - exp(-d * u_FogDensity);
    }
    else
    {
        float d = max(dist - u_FogStart, 0.0);
        float expTerm = d * u_FogDensity;
        fogFactor = 1.0 - exp(-(expTerm * expTerm));
    }

    fogFactor = clamp(fogFactor, 0.0, 1.0);
    FragColor = vec4(u_FogColor, fogFactor);
}
