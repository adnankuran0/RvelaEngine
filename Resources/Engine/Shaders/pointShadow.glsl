#shader vertex
#version 460 core
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_AMD_vertex_shader_layer : enable
#extension GL_NV_viewport_array2 : enable
#define USE_MATERIAL_UBO

layout (location = 0) in vec3 aPos;
layout (location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"
#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"

#ifdef SKELETAL
layout (location = 4) in uvec4 aBoneIDs;
layout (location = 5) in vec4 aWeights;

const int MAX_BONES = 200;
uniform mat4 u_BoneMatrices[MAX_BONES];
#else
#include "Common/Billboard.glsl"
#endif

uniform mat4 model;
uniform mat4 shadowMatrix;  
uniform int baseLayer;
uniform int currentFace;    

out vec4 FragPos;
out vec2 TexCoords;
flat out int v_InstanceIdx;

void main()
{
    TexCoords = aTexCoords * UVScale + UVOffset;

#ifdef SKELETAL
    v_InstanceIdx = -1;
    mat4 skinMatrix = mat4(0.0);
    float totalWeight = 0.0;

    for (int i = 0; i < 4; ++i)
    {
        if (aWeights[i] <= 0.0) continue;
        if (aBoneIDs[i] < MAX_BONES)
        {
            skinMatrix += u_BoneMatrices[aBoneIDs[i]] * aWeights[i];
            totalWeight += aWeights[i];
        }
    }

    if (totalWeight <= 0.0001)
        skinMatrix = mat4(1.0);

    vec4 skinnedPos = skinMatrix * vec4(aPos, 1.0);
    FragPos = model * skinnedPos;
#else
    int instIdx = (u_UseInstancing != 0) ? (u_InstanceOffset + gl_InstanceID) : -1;
    v_InstanceIdx = instIdx;
    mat4 instModel = (instIdx >= 0) ? u_Instances[instIdx].model : model;
    BillboardTransform bb = CalculateBillboard(billboardMode, instModel, view, aPos, camPos);
    FragPos = bb.worldPos;
#endif

    gl_Position = shadowMatrix * FragPos;
    gl_Layer = baseLayer + currentFace;
}

#shader fragment
#version 460 core
#define USE_MATERIAL_UBO
#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"
#include "Common/Dither.glsl"

in vec4 FragPos;
in vec2 TexCoords;
flat in int v_InstanceIdx;

layout(binding = 0) uniform sampler2D albedoMap;
uniform float u_VisibilityFade = 1.0;

uniform vec3 lightPos;
uniform float far_plane;

void main()
{
    float effVisFade = (v_InstanceIdx >= 0) ? u_Instances[v_InstanceIdx].visibilityFade : u_VisibilityFade;
    if (effVisFade < 1.0 && GetDitherThreshold(gl_FragCoord.xy) > effVisFade)
        discard;

    if (transparencyMode == 1)
        discard;

    if (transparencyMode == 2 || transparencyMode == 3) {
        float alpha = (useAlbedoMap ? texture(albedoMap, TexCoords).a : 1.0) * albedoColor.a;
        if (alpha < alphaCutoff)
            discard;
    }

    float lightDistance = length(FragPos.xyz - lightPos);
    lightDistance = lightDistance / far_plane;
    gl_FragDepth = lightDistance;
}
