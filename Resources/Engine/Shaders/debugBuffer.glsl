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

#include "Common/Camera.glsl"
#include "Common/Depth.glsl"

in vec2 TexCoords;
out vec4 FragColor;

uniform int u_Mode;
uniform int u_Layer;
uniform int u_Face;
uniform float u_Near;
uniform float u_Far;

layout(binding = 0) uniform sampler2D u_Texture2D;
layout(binding = 1) uniform sampler2DArray u_TextureArray;
layout(binding = 2) uniform usampler2D u_TextureUInt;
layout(binding = 3) uniform samplerCubeArray u_TextureCubeArray;

vec3 CubemapFaceDirection(int face, vec2 uv)
{
    if (face == 0)      return vec3( 1.0, -uv.y, -uv.x);
    else if (face == 1) return vec3(-1.0, -uv.y,  uv.x);
    else if (face == 2) return vec3( uv.x,  1.0,  uv.y);
    else if (face == 3) return vec3( uv.x, -1.0, -uv.y);
    else if (face == 4) return vec3( uv.x, -uv.y,  1.0);
    return vec3(-uv.x, -uv.y, -1.0);
}

void main()
{
    if (u_Mode == 0)
    {
        FragColor = texture(u_Texture2D, TexCoords);
    }
    else if (u_Mode == 1)
    {
        vec3 n = texture(u_Texture2D, TexCoords).xyz;
        if (dot(n, n) < 0.0001)
            FragColor = vec4(0.06, 0.07, 0.09, 1.0);
        else
            FragColor = vec4(normalize(mat3(invView) * n) * 0.5 + 0.5, 1.0);
    }
    else if (u_Mode == 2)
    {
        float d = texture(u_Texture2D, TexCoords).r;
        if (d >= 0.99999)
            FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        else
            FragColor = vec4(vec3(1.0 - LinearizeDepth01(d, u_Near, u_Far)), 1.0);
    }
    else if (u_Mode == 3 || u_Mode == 4 || u_Mode == 5 || u_Mode == 14)
    {
        FragColor = vec4(vec3(texture(u_Texture2D, TexCoords).r), 1.0);
    }
    else if (u_Mode == 6 || u_Mode == 7 || u_Mode == 10 || u_Mode == 11 || u_Mode == 13)
    {
        FragColor = vec4(texture(u_Texture2D, TexCoords).rgb, 1.0);
    }
    else if (u_Mode == 8 || u_Mode == 9)
    {
        float shadowDepth = texture(u_TextureArray, vec3(TexCoords, float(u_Layer))).r;
        FragColor = vec4(vec3(shadowDepth), 1.0);
    }
    else if (u_Mode == 12)
    {
        uint id = texture(u_TextureUInt, TexCoords).r;
        if (id == 0u)
        {
            FragColor = vec4(0.04, 0.04, 0.05, 1.0);
        }
        else
        {
            float r = float((id * 97u) % 255u) / 255.0;
            float g = float((id * 191u + 37u) % 255u) / 255.0;
            float b = float((id * 313u + 83u) % 255u) / 255.0;
            FragColor = vec4(r, g, b, 1.0);
        }
    }
    else if (u_Mode == 15)
    {
        vec3 dir = vec3(0.0);
        bool isBorder = false;

        if (u_Face < 0)
        {
            float colF = TexCoords.x * 3.0;
            float rowF = TexCoords.y * 2.0;
            int col = clamp(int(colF), 0, 2);
            int row = clamp(int(rowF), 0, 1);

            vec2 cellUV = vec2(fract(colF), fract(rowF));
            isBorder = (cellUV.x < 0.015 || cellUV.x > 0.985 || cellUV.y < 0.02 || cellUV.y > 0.98);
            dir = CubemapFaceDirection(row * 3 + col, cellUV * 2.0 - 1.0);
        }
        else
        {
            dir = CubemapFaceDirection(clamp(u_Face, 0, 5), TexCoords * 2.0 - 1.0);
        }

        if (isBorder)
            FragColor = vec4(0.2, 0.2, 0.25, 1.0);
        else
            FragColor = vec4(vec3(texture(u_TextureCubeArray, vec4(dir, float(u_Layer))).r), 1.0);
    }
    else if (u_Mode == 18)
    {
        vec2 counts = texture(u_Texture2D, TexCoords).rg;
        float total = counts.r + counts.g;
        if (total < 0.5)
            FragColor = vec4(0.02, 0.02, 0.03, 1.0);
        else if (total < 1.5)
            FragColor = vec4(0.05, 0.20, 0.65, 1.0);
        else if (total < 2.5)
            FragColor = vec4(0.0, 0.65, 0.75, 1.0);
        else if (total < 3.5)
            FragColor = vec4(0.10, 0.75, 0.20, 1.0);
        else if (total < 5.5)
            FragColor = vec4(0.95, 0.85, 0.10, 1.0);
        else if (total < 7.5)
            FragColor = vec4(0.98, 0.45, 0.05, 1.0);
        else if (total < 12.5)
            FragColor = vec4(0.95, 0.10, 0.10, 1.0);
        else
            FragColor = vec4(1.0, 1.0, 1.0, 1.0);
    }
    else
    {
        FragColor = texture(u_Texture2D, TexCoords);
    }
}
