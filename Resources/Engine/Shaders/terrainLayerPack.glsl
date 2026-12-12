#shader vertex
#version 460 core

#include "Common/FullscreenQuad.glsl"

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 v_UV;

void main()
{
    OutputFullscreenQuad(aPos, aTexCoords, v_UV);
}

#shader fragment
#version 460 core

in vec2 v_UV;

layout(location = 0) out vec4 o_AlbedoHeight;
layout(location = 1) out vec2 o_NormalRG;
layout(location = 2) out vec4 o_ARM;

layout(binding = 0) uniform sampler2D u_SrcAlbedo;
layout(binding = 1) uniform sampler2D u_SrcNormal;
layout(binding = 2) uniform sampler2D u_SrcARM;
layout(binding = 3) uniform sampler2D u_SrcRoughness;
layout(binding = 4) uniform sampler2D u_SrcMetallic;
layout(binding = 5) uniform sampler2D u_SrcHeight;

uniform bool u_HasAlbedo;
uniform bool u_HasNormal;
uniform bool u_HasARM;
uniform bool u_HasRoughness;
uniform bool u_HasMetallic;
uniform bool u_HasHeight;

vec3 LinearToSRGBExact(vec3 c)
{
    c = max(c, vec3(0.0));
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

void main()
{
    vec3 linearAlbedo = u_HasAlbedo ? texture(u_SrcAlbedo, v_UV).rgb : vec3(1.0);
    float heightVal = u_HasHeight ? texture(u_SrcHeight, v_UV).r : 0.5;
    o_AlbedoHeight = vec4(clamp(LinearToSRGBExact(linearAlbedo), 0.0, 1.0), clamp(heightVal, 0.0, 1.0));

    vec2 normalRG = u_HasNormal ? texture(u_SrcNormal, v_UV).rg : vec2(0.5, 0.5);
    o_NormalRG = clamp(normalRG, 0.0, 1.0);

    float ao = 1.0;
    float rough = 1.0;
    float metal = 0.0;

    if (u_HasARM)
    {
        vec3 arm = texture(u_SrcARM, v_UV).rgb;
        ao = arm.r;
        rough = arm.g;
        metal = arm.b;
    }
    else
    {
        if (u_HasRoughness) rough = texture(u_SrcRoughness, v_UV).r;
        if (u_HasMetallic)  metal = texture(u_SrcMetallic, v_UV).r;
    }

    o_ARM = vec4(clamp(ao, 0.0, 1.0), clamp(rough, 0.0, 1.0), clamp(metal, 0.0, 1.0), 1.0);
}
