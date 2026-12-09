#shader vertex
#version 460 core

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main()
{
    TexCoords = aTexCoords;
    gl_Position = vec4(aPos, 0.0, 1.0);
}

#shader fragment
#version 460 core

in vec2 TexCoords;
out vec2 FragColor;

layout(binding = 0) uniform sampler2D u_DepthTexture;

uniform mat4 u_CurrUnjitterMatrix;
uniform mat4 u_PrevReprojMatrix;
uniform int u_PrevValid;

void main()
{
    if (u_PrevValid == 0)
    {
        FragColor = vec2(0.0);
        return;
    }

    float depth = texture(u_DepthTexture, TexCoords).r;
    vec4 clipPos = vec4(TexCoords * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);

    vec4 currClip = u_CurrUnjitterMatrix * clipPos;
    vec4 prevClip = u_PrevReprojMatrix * clipPos;

    if (currClip.w <= 1e-5 || prevClip.w <= 1e-5)
    {
        FragColor = vec2(0.0);
        return;
    }

    vec2 currUV = (currClip.xy / currClip.w) * 0.5 + 0.5;
    vec2 prevUV = (prevClip.xy / prevClip.w) * 0.5 + 0.5;

    FragColor = currUV - prevUV;
}
