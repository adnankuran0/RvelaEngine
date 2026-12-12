#shader vertex
#version 460 core
#define USE_MATERIAL_UBO

layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"
#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"
#include "Common/Skinning.glsl"
#include "Common/Billboard.glsl"

uniform mat4 model;
uniform mat4 lightSpaceMatrix;

out vec2 TexCoords;
flat out int v_InstanceIdx;

void main()
{
    TexCoords = aTexCoords * UVScale + UVOffset;

#ifdef SKELETAL
    v_InstanceIdx = -1;
    vec4 worldPos = model * (ComputeSkinMatrix() * vec4(aPos, 1.0));
    gl_Position = lightSpaceMatrix * worldPos;
#else
    int instIdx = (u_UseInstancing != 0) ? GetInstanceIndex() : -1;
    v_InstanceIdx = instIdx;
    mat4 instModel = (instIdx >= 0) ? u_Instances[instIdx].model : model;
    BillboardTransform bb = CalculateBillboard(billboardMode, instModel, view, aPos, camPos);
    gl_Position = lightSpaceMatrix * bb.worldPos;
#endif
}

#shader fragment
#version 460 core
#define USE_MATERIAL_UBO

#include "Common/MaterialUBO.glsl"
#include "Common/InstanceData.glsl"
#include "Common/Dither.glsl"

in vec2 TexCoords;
flat in int v_InstanceIdx;

layout(binding = 0) uniform sampler2D albedoMap;
uniform float u_VisibilityFade = 1.0;

void main()
{
    float effVisFade = (v_InstanceIdx >= 0) ? u_Instances[v_InstanceIdx].visibilityFade : u_VisibilityFade;
    if (effVisFade < 1.0 && GetDitherThreshold(gl_FragCoord.xy) > effVisFade)
        discard;

    if (transparencyMode == 1)
        discard;

    if (transparencyMode == 2 || transparencyMode == 3)
    {
        float alpha = (useAlbedoMap ? texture(albedoMap, TexCoords).a : 1.0) * albedoColor.a;
        if (alpha < alphaCutoff)
            discard;
    }
}
