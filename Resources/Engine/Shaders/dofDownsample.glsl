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

layout(location = 0) out vec4 OutFar;
layout(location = 1) out vec4 OutNear;

in vec2 TexCoords;

layout(binding = 0) uniform sampler2D u_ColorTexture;
layout(binding = 1) uniform sampler2D u_CoCTexture;

uniform vec2 u_FullTexelSize;

float Luminance(vec3 c)
{
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

void main()
{
    vec2 offsets[4] = vec2[4](
        vec2(-0.5, -0.5),
        vec2( 0.5, -0.5),
        vec2(-0.5,  0.5),
        vec2( 0.5,  0.5)
    );

    vec3 farColorSum = vec3(0.0);
    float farWeightSum = 0.0;
    float farCoCSum = 0.0;

    vec3 nearPremulSum = vec3(0.0);
    float nearCoCSum = 0.0;

    for (int i = 0; i < 4; ++i)
    {
        vec2 uv = clamp(TexCoords + offsets[i] * u_FullTexelSize, vec2(0.0005), vec2(0.9995));
        vec3 col = max(texture(u_ColorTexture, uv).rgb, vec3(0.0));
        float coc = texture(u_CoCTexture, uv).r;

        float karis = 1.0 / (1.0 + Luminance(col));

        float farCoC = max(coc, 0.0);
        float fw = farCoC * karis;
        farColorSum += col * fw;
        farWeightSum += fw;
        farCoCSum += farCoC;

        float nearCoC = max(-coc, 0.0);
        nearPremulSum += col * nearCoC;
        nearCoCSum += nearCoC;
    }

    vec3 farColor = (farWeightSum > 1e-5) ? (farColorSum / farWeightSum) : vec3(0.0);
    float avgFarCoC = farCoCSum * 0.25;
    OutFar = vec4(farColor, avgFarCoC);

    OutNear = vec4(nearPremulSum * 0.25, nearCoCSum * 0.25);
}
