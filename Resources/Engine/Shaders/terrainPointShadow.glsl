#shader vertex
#version 460 core
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_AMD_vertex_shader_layer : enable
#extension GL_NV_viewport_array2 : enable

layout(location = 0) in vec3 aGridPos;
layout(location = 1) in vec4 aNodeOffsetScale;
layout(location = 2) in vec2 aNodeMorph;

#include "Common/TerrainCommon.glsl"

uniform mat4 shadowMatrix;
uniform int baseLayer;
uniform int currentFace;

out vec4 v_WorldPos;
out vec2 v_TerrainUV;

void main()
{
    TerrainVertexOutput tv = EvaluateCDLODVertex(aGridPos, aNodeOffsetScale, aNodeMorph);
    v_WorldPos = tv.worldPos;
    v_TerrainUV = tv.terrainUV;
    gl_Position = shadowMatrix * tv.worldPos;
    gl_Layer = baseLayer + currentFace;
}

#shader fragment
#version 460 core

#include "Common/TerrainCommon.glsl"

in vec4 v_WorldPos;
in vec2 v_TerrainUV;

uniform vec3 lightPos;
uniform float far_plane;

void main()
{
    if (IsTerrainHole(v_TerrainUV))
        discard;

    float lightDistance = length(v_WorldPos.xyz - lightPos);
    gl_FragDepth = lightDistance / far_plane;
}
