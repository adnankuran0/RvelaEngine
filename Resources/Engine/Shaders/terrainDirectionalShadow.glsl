#shader vertex
#version 460 core

layout(location = 0) in vec3 aGridPos;
layout(location = 1) in vec4 aNodeOffsetScale;
layout(location = 2) in vec2 aNodeMorph;

#include "Common/TerrainCommon.glsl"

uniform mat4 lightSpaceMatrix;

out vec2 v_TerrainUV;

void main()
{
    TerrainVertexOutput tv = EvaluateCDLODVertex(aGridPos, aNodeOffsetScale, aNodeMorph);
    v_TerrainUV = tv.terrainUV;
    gl_Position = lightSpaceMatrix * tv.worldPos;
}

#shader fragment
#version 460 core

#include "Common/TerrainCommon.glsl"

in vec2 v_TerrainUV;

void main()
{
#ifndef NO_TERRAIN_HOLES
    if (IsTerrainHole(v_TerrainUV))
        discard;
#endif
}
