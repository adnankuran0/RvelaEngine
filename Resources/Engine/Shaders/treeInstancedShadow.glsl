#shader vertex
#version 460 core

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
uniform mat4 lightSpaceMatrix;
uniform vec2 UVScale;
uniform vec2 UVOffset;

out vec2 v_UV;
out float v_Fade;

void main()
{
    TreeInstanceGPU inst = b_TreeInstances[u_InstanceOffset + uint(gl_InstanceID)];
    v_Fade = inst.fadePad.x;
    v_UV = aTexCoords * UVScale + UVOffset;
    gl_Position = lightSpaceMatrix * (inst.model * vec4(aPos, 1.0));
}

#shader fragment
#version 460 core

#include "Common/Dither.glsl"

in vec2 v_UV;
in float v_Fade;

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
}
