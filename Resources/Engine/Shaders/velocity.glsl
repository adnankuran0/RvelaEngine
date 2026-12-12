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

in vec2 TexCoords;
layout(location = 0) out vec2 outVelocity;
layout(location = 1) out float outLinearDepth;

layout(binding = 0) uniform sampler2D u_DepthTexture;

uniform mat4 u_CurrUnjitterMatrix;
uniform mat4 u_PrevReprojMatrix;
uniform int u_PrevValid;
uniform float u_NearPlane;
uniform float u_FarPlane;

void main()
{
    float depth = texture(u_DepthTexture, TexCoords).r;
    outLinearDepth = LinearizeDepth(depth, u_NearPlane, u_FarPlane);

    if (u_PrevValid == 0)
    {
        outVelocity = vec2(0.0);
        return;
    }

    vec4 clipPos = vec4(TexCoords * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 currClip = u_CurrUnjitterMatrix * clipPos;
    vec4 prevClip = u_PrevReprojMatrix * clipPos;

    if (currClip.w <= 1e-5 || prevClip.w <= 1e-5)
    {
        outVelocity = vec2(0.0);
        return;
    }

    vec2 currUV = (currClip.xy / currClip.w) * 0.5 + 0.5;
    vec2 prevUV = (prevClip.xy / prevClip.w) * 0.5 + 0.5;

    outVelocity = currUV - prevUV;
}
