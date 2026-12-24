#shader vertex
#version 460 core
#ifdef POINT_SHADOW
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_AMD_vertex_shader_layer : enable
#extension GL_NV_viewport_array2 : enable
#endif

layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aTexCoords;

#include "Common/TreeCommon.glsl"

uniform uint u_InstanceOffset;
#ifdef POINT_SHADOW
uniform mat4 shadowMatrix;
uniform int baseLayer;
uniform int currentFace;
out vec4 v_FragPos;
#else
uniform mat4 lightSpaceMatrix;
#endif
uniform vec2 UVScale;
uniform vec2 UVOffset;

out vec2 v_UV;

void main()
{
    mat4 model = b_TreeInstances[u_InstanceOffset + uint(gl_InstanceID)].model;
    v_UV = aTexCoords * UVScale + UVOffset;
    vec4 worldPos = model * vec4(aPos, 1.0);
#ifdef POINT_SHADOW
    v_FragPos = worldPos;
    gl_Position = shadowMatrix * worldPos;
    gl_Layer = baseLayer + currentFace;
#else
    gl_Position = lightSpaceMatrix * worldPos;
#endif
}

#shader fragment
#version 460 core

in vec2 v_UV;
#ifdef POINT_SHADOW
in vec4 v_FragPos;
uniform vec3 lightPos;
uniform float far_plane;
#endif

layout(binding = 0) uniform sampler2D albedoMap;
uniform bool useAlbedoMap;
uniform vec4 albedoColor;
uniform int transparencyMode;
uniform float alphaCutoff;

void main()
{
#ifndef OPAQUE_TREE_SHADOW
    if (transparencyMode > 0)
    {
        float a = (useAlbedoMap ? texture(albedoMap, v_UV).a : 1.0) * albedoColor.a;
        if (a < alphaCutoff)
            discard;
    }
#endif

#ifdef POINT_SHADOW
    gl_FragDepth = length(v_FragPos.xyz - lightPos) / far_plane;
#endif
}
