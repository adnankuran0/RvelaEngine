#shader vertex
#version 460 core
#define SMAA_GLSL_4
#define SMAA_INCLUDE_VS 1
#define SMAA_INCLUDE_PS 0
uniform vec4 u_SMAARTMetrics;
#define SMAA_RT_METRICS u_SMAARTMetrics
#include "Common/SMAA.glsl"

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 TexCoords;
out vec4 Offset;

void main()
{
    TexCoords = aTexCoords;
    SMAANeighborhoodBlendingVS(TexCoords, Offset);
    gl_Position = vec4(aPos, 0.0, 1.0);
}

#shader fragment
#version 460 core
#define SMAA_GLSL_4
#define SMAA_INCLUDE_VS 0
#define SMAA_INCLUDE_PS 1
uniform vec4 u_SMAARTMetrics;
#define SMAA_RT_METRICS u_SMAARTMetrics
#include "Common/SMAA.glsl"

in vec2 TexCoords;
in vec4 Offset;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_ColorTex;
layout(binding = 1) uniform sampler2D u_BlendTex;

void main()
{
    FragColor = SMAANeighborhoodBlendingPS(TexCoords, Offset, u_ColorTex, u_BlendTex);
}
