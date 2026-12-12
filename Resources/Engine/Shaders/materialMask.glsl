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
uniform float u_OutlineWidth;
uniform bool u_OutlineFixedSize;

out vec2 TexCoords;
out float v_Width;

void main()
{
    TexCoords = aTexCoords * UVScale + UVOffset;

#ifdef SKELETAL
    vec4 worldPos = model * (ComputeSkinMatrix() * vec4(aPos, 1.0));
    vec4 clipPos = projection * view * worldPos;
#else
    BillboardTransform bb = CalculateBillboard(billboardMode, model, view, aPos, camPos);
    vec4 clipPos = projection * view * bb.worldPos;
#endif

    gl_Position = clipPos;
    v_Width = u_OutlineFixedSize ? u_OutlineWidth : clamp(u_OutlineWidth * (5.0 / max(clipPos.w, 0.5)), 0.5, 12.0);
}

#shader fragment
#version 460 core

in vec2 TexCoords;
in float v_Width;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_Info;

uniform vec4 u_OutlineColor;
uniform bool u_OutlineXRay;
layout(binding = 0) uniform sampler2D albedoMap;
uniform bool useAlbedoMap;
uniform vec4 albedoColor;
uniform int transparencyMode;
uniform float alphaCutoff;

void main()
{
    if (transparencyMode == 2 || transparencyMode == 3)
    {
        float alpha = (useAlbedoMap ? texture(albedoMap, TexCoords).a : 1.0) * albedoColor.a;
        if (alpha < alphaCutoff)
            discard;
    }

    o_Color = u_OutlineColor;
    o_Info = vec4(v_Width, u_OutlineXRay ? 1.0 : 0.0, gl_FragCoord.z, 1.0);
}
