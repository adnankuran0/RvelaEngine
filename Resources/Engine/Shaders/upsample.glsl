#shader vertex
#version 460 core

#include "Common/FullscreenQuad.glsl"

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main()
{
    OutputFullscreenQuad(aPos, aTexCoords, TexCoords);
}

#shader fragment
#version 460 core

in vec2 TexCoords;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_LowMip;

uniform float u_Intensity = 1.0;
uniform float u_Radius = 1.0;

void main()
{
    vec2 d = (0.5 / vec2(max(textureSize(u_LowMip, 0), ivec2(1)))) * u_Radius;

    // 4-tap bilinear tent filter (smoother and faster than 5-tap plus or 9-tap box)
    vec3 up = texture(u_LowMip, clamp(TexCoords + vec2(-d.x, -d.y), vec2(0.0), vec2(1.0))).rgb;
    up     += texture(u_LowMip, clamp(TexCoords + vec2( d.x, -d.y), vec2(0.0), vec2(1.0))).rgb;
    up     += texture(u_LowMip, clamp(TexCoords + vec2(-d.x,  d.y), vec2(0.0), vec2(1.0))).rgb;
    up     += texture(u_LowMip, clamp(TexCoords + vec2( d.x,  d.y), vec2(0.0), vec2(1.0))).rgb;

    FragColor = vec4(up * (0.25 * u_Intensity), 1.0);
}
