#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#define RVELA_CUSTOM_VS
#include "Common/Camera.glsl"
#include "Common/Skinning.glsl"
#include "Common/Billboard.glsl"
#include "Common/CustomShaderMacros.glsl"
#include "Common/CustomGrassInstancing.glsl"

#ifndef SKELETAL
uniform int billboardMode;
#endif

out vec2 TexCoords;

uniform mat4 model;
uniform mat3 normalMatrix;
uniform mat4 lightSpaceMatrix;
uniform float u_Time;
uniform vec2 UVScale;
uniform vec2 UVOffset;

#ifdef GRASS_INSTANCED
out float v_GrassFade;
#endif

// === USER_GLOBALS_VERTEX ===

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

#ifdef GRASS_INSTANCED
    mat4 grassModel;
    mat3 grassNormalMatrix;
    BuildCustomGrassMatrices(b_Instances[gl_InstanceID], grassModel, grassNormalMatrix, v_GrassFade);
    #undef MODEL_MATRIX
    #undef MODEL
    #define MODEL_MATRIX grassModel
    #define MODEL grassModel
#endif

    // === USER_VERTEX_CODE ===

    TexCoords = UV * UVScale + UVOffset;

#ifdef GRASS_INSTANCED
    vec4 worldPos = grassModel * vec4(VERTEX, 1.0);
#elif defined(SKELETAL)
    vec4 worldPos = model * (ComputeSkinMatrix() * vec4(VERTEX, 1.0));
#else
    BillboardTransform bb = CalculateBillboard(billboardMode, model, view, VERTEX, camPos);
    vec4 worldPos = bb.worldPos;
#endif

    gl_Position = (POSITION == vec4(0.0)) ? (lightSpaceMatrix * worldPos) : POSITION;
}

#shader fragment
#version 460 core

#include "Common/Dither.glsl"

in vec2 TexCoords;

#ifdef GRASS_INSTANCED
in float v_GrassFade;
#endif

layout(binding = 0) uniform sampler2D albedoMap;
uniform bool useAlbedoMap;
uniform vec4 albedoColor;
uniform int transparencyMode;
uniform float alphaCutoff;

void main()
{
#ifdef GRASS_INSTANCED
    if (v_GrassFade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_GrassFade)
        discard;
#endif
    if (transparencyMode == 1)
        discard;

    if (transparencyMode == 2 || transparencyMode == 3)
    {
        float alpha = (useAlbedoMap ? texture(albedoMap, TexCoords).a : 1.0) * albedoColor.a;
        if (alpha < alphaCutoff)
            discard;
    }
}
