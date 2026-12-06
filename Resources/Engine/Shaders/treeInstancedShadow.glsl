#shader vertex
#version 460 core
#ifdef POINT_SHADOW
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_AMD_vertex_shader_layer : enable
#extension GL_NV_viewport_array2 : enable
#endif

layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aTexCoords;

struct TreeInstanceGPU
{
    mat4 model;
    vec4 fadePad;
};

layout(std430, binding = 4) readonly buffer TreeInstanceBuffer
{
    TreeInstanceGPU b_TreeInstances[];
};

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
out float v_Fade;

void main()
{
    TreeInstanceGPU inst = b_TreeInstances[u_InstanceOffset + uint(gl_InstanceID)];
    v_Fade = inst.fadePad.x;
    v_UV = aTexCoords * UVScale + UVOffset;
    vec4 worldPos = inst.model * vec4(aPos, 1.0);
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

#include "Common/Dither.glsl"

in vec2 v_UV;
in float v_Fade;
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
    if (v_Fade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_Fade)
        discard;

    if (transparencyMode > 0)
    {
        float a = (useAlbedoMap ? texture(albedoMap, v_UV).a : 1.0) * albedoColor.a;
        if (a < alphaCutoff)
            discard;
    }

#ifdef POINT_SHADOW
    float lightDistance = length(v_FragPos.xyz - lightPos);
    gl_FragDepth = lightDistance / far_plane;
#endif
}
