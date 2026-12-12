#shader vertex
#version 460 core
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_AMD_vertex_shader_layer : enable
#extension GL_NV_viewport_array2 : enable

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#define RVELA_CUSTOM_VS
#include "Common/Camera.glsl"
#include "Common/Skinning.glsl"
#include "Common/Billboard.glsl"
#include "Common/CustomShaderMacros.glsl"

#ifndef SKELETAL
uniform int billboardMode;
#endif

uniform mat4 model;
uniform mat3 normalMatrix;
uniform mat4 shadowMatrix;
uniform int baseLayer;
uniform int currentFace;
uniform float u_Time;
uniform vec2 UVScale;
uniform vec2 UVOffset;

// === USER_GLOBALS_VERTEX ===

out vec4 FragPos;
out vec2 TexCoords;

void main()
{
    vec3 VERTEX = aPos;
    vec3 NORMAL = aNormal;
    vec3 TANGENT = aTangent;
    vec3 rawB = cross(aNormal, aTangent);
    vec3 BINORMAL = (dot(rawB, rawB) > 1e-6) ? normalize(rawB) : vec3(0.0, 0.0, 1.0);
    vec3 BITANGENT = BINORMAL;
    vec2 UV = aTexCoords;
    vec4 COLOR = vec4(1.0);
    vec4 POSITION = vec4(0.0);

    // === USER_VERTEX_CODE ===

    TexCoords = UV * UVScale + UVOffset;

#ifdef SKELETAL
    FragPos = model * (ComputeSkinMatrix() * vec4(VERTEX, 1.0));
#else
    BillboardTransform bb = CalculateBillboard(billboardMode, model, view, VERTEX, camPos);
    FragPos = bb.worldPos;
#endif

    gl_Position = (POSITION == vec4(0.0)) ? (shadowMatrix * FragPos) : POSITION;
    gl_Layer = baseLayer + currentFace;
}

#shader fragment
#version 460 core

in vec4 FragPos;
in vec2 TexCoords;

layout(binding = 0) uniform sampler2D albedoMap;
uniform bool useAlbedoMap;
uniform vec4 albedoColor;
uniform int transparencyMode;
uniform float alphaCutoff;

uniform vec3 lightPos;
uniform float far_plane;

void main()
{
    if (transparencyMode == 1)
        discard;

    if (transparencyMode == 2 || transparencyMode == 3)
    {
        float alpha = (useAlbedoMap ? texture(albedoMap, TexCoords).a : 1.0) * albedoColor.a;
        if (alpha < alphaCutoff)
            discard;
    }

    gl_FragDepth = length(FragPos.xyz - lightPos) / far_plane;
}
