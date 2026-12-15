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

out vec4 FragColor;
in vec2 TexCoords;

layout(binding = 0) uniform sampler2D u_ScreenTexture;
layout(binding = 1) uniform sampler2D u_CoCTexture;
layout(binding = 2) uniform sampler2D u_FarBokehTexture;
layout(binding = 3) uniform sampler2D u_NearBokehTexture;

void main()
{
    vec4 sharp = texture(u_ScreenTexture, TexCoords);
    float coc = texture(u_CoCTexture, TexCoords).r;
    vec4 farBokeh = texture(u_FarBokehTexture, TexCoords);
    vec4 nearBokeh = texture(u_NearBokehTexture, TexCoords);

    float farBlend = smoothstep(0.02, 0.35, max(coc, 0.0));
    vec3 color = mix(sharp.rgb, farBokeh.rgb, farBlend);
    color = mix(color, nearBokeh.rgb, clamp(nearBokeh.a, 0.0, 1.0));

    FragColor = vec4(color, sharp.a);
}
