#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"
#include "Common/Skinning.glsl"
#include "Common/Billboard.glsl"

#ifndef SKELETAL
uniform int billboardMode;
#endif

uniform mat4 model;
uniform vec2 UVScale;
uniform vec2 UVOffset;

out vec2 TexCoords;

void main()
{
    TexCoords = aTexCoords * UVScale + UVOffset;

#ifdef SKELETAL
    vec4 worldPos = model * (ComputeSkinMatrix() * vec4(aPos, 1.0));
    gl_Position = projection * view * worldPos;
#else
    BillboardTransform bb = CalculateBillboard(billboardMode, model, view, aPos, camPos);
    gl_Position = projection * view * bb.worldPos;
#endif
}

#shader fragment
#version 460 core

in vec2 TexCoords;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D albedoMap;
uniform bool useAlbedoMap;
uniform vec4 albedoColor;
uniform int transparencyMode;
uniform float alphaCutoff;
uniform vec4 u_OverdrawIncrement;

void main()
{
    if (transparencyMode == 2 || transparencyMode == 3)
    {
        float alpha = (useAlbedoMap ? texture(albedoMap, TexCoords).a : 1.0) * albedoColor.a;
        if (alpha < alphaCutoff)
            discard;
    }

    FragColor = u_OverdrawIncrement;
}
