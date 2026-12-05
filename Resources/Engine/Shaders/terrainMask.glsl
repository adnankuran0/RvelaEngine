#shader vertex
#version 460 core

layout(location = 0) in vec3 aGridPos;
layout(location = 1) in vec4 aNodeOffsetScale;
layout(location = 2) in vec2 aNodeMorph;

#include "Common/Camera.glsl"
#include "Common/TerrainCommon.glsl"

out vec2 v_TerrainUV;

void main()
{
    TerrainVertexOutput tv = EvaluateCDLODVertex(aGridPos, aNodeOffsetScale, aNodeMorph);
    v_TerrainUV = tv.terrainUV;
    gl_Position = projection * view * tv.worldPos;
}

#shader fragment
#version 460 core

#include "Common/TerrainCommon.glsl"

in vec2 v_TerrainUV;

layout(location = 0) out vec4 FragColor;

uniform vec4 u_Color;

void main()
{
    if (IsTerrainHole(v_TerrainUV))
        discard;

    FragColor = u_Color;
}
