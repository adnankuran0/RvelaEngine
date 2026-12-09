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
out vec2 PixCoord;
out vec4 Offset[3];

void main()
{
    TexCoords = aTexCoords;
    SMAABlendingWeightCalculationVS(TexCoords, PixCoord, Offset);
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
in vec2 PixCoord;
in vec4 Offset[3];
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_EdgesTex;
layout(binding = 1) uniform sampler2D u_AreaTex;
layout(binding = 2) uniform sampler2D u_SearchTex;

void main()
{
    FragColor = SMAABlendingWeightCalculationPS(TexCoords, PixCoord, Offset, u_EdgesTex, u_AreaTex, u_SearchTex, vec4(0.0));
}
