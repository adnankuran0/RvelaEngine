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

out float FragDilatedCoC;
in vec2 TexCoords;

layout(binding = 0) uniform sampler2D u_NearCoCTexture;

uniform vec2 u_TexelSize;
uniform vec2 u_Direction;
uniform float u_MaxBlurRadius;
uniform int u_ReadAlpha;

float SampleCoC(vec2 uv)
{
    vec4 s = texture(u_NearCoCTexture, uv);
    return (u_ReadAlpha != 0) ? s.a : s.r;
}

void main()
{
    int radius = clamp(int(ceil(u_MaxBlurRadius * 0.5)), 1, 8);
    float maxCoC = SampleCoC(TexCoords);

    for (int i = -radius; i <= radius; ++i)
    {
        if (i == 0) continue;
        vec2 uv = clamp(TexCoords + u_Direction * (float(i) * u_TexelSize), vec2(0.0005), vec2(0.9995));
        float c = SampleCoC(uv);
        float falloff = 1.0 - (abs(float(i)) / float(radius + 1)) * 0.15;
        maxCoC = max(maxCoC, c * falloff);
    }

    FragDilatedCoC = clamp(maxCoC, 0.0, 1.0);
}
