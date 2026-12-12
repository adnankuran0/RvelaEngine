#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

uniform mat4 u_Projection;
uniform mat4 u_View;
uniform mat4 u_Model;

out vec3 v_FragPos;
out vec3 v_Normal;
out vec3 v_LocalPos;
out vec3 v_LocalNormal;
out vec2 v_TexCoords;

void main()
{
    vec4 worldPos = u_Model * vec4(aPos, 1.0);
    v_FragPos = worldPos.xyz;
    v_Normal = transpose(inverse(mat3(u_Model))) * aNormal;
    v_LocalPos = aPos;
    v_LocalNormal = aNormal;
    v_TexCoords = aTexCoords;
    gl_Position = u_Projection * u_View * worldPos;
}

#shader fragment
#version 460 core

#include "Common/NormalMapping.glsl"
#include "Common/PBR.glsl"

out vec4 FragColor;

in vec3 v_FragPos;
in vec3 v_Normal;
in vec3 v_LocalPos;
in vec3 v_LocalNormal;
in vec2 v_TexCoords;

uniform vec4 u_AlbedoColor;
uniform bool u_UseAlbedoMap;
layout(binding = 0) uniform sampler2D u_AlbedoMap;

uniform vec2 u_UVScale;
uniform vec2 u_UVOffset;
uniform bool u_UseTriplanar;
uniform bool u_UseWorldTriplanar;
uniform float u_TriplanarSharpness;

uniform vec3 u_EmissiveColor;
uniform float u_EmissiveIntensity;

uniform vec3 u_LightDir;
uniform vec3 u_LightColor;
uniform vec3 u_AmbientColor;

struct CapturePointLight
{
    vec4 positionRadius;
    vec4 colorIntensity;
};

uniform int u_PointLightCount;
uniform CapturePointLight u_PointLights[16];

void main()
{
    vec3 N = normalize(v_Normal);
    if (!gl_FrontFacing) N = -N;

    vec4 baseColor = u_AlbedoColor;
    if (u_UseAlbedoMap)
    {
        if (u_UseTriplanar)
        {
            vec3 triPos = u_UseWorldTriplanar ? v_FragPos : v_LocalPos;
            vec3 triNorm = u_UseWorldTriplanar ? N : normalize(v_LocalNormal);
            vec3 triP = triPos * u_UVScale.x + vec3(u_UVOffset.x, u_UVOffset.y, 0.0);
            vec3 weights = GetTriplanarWeights(triNorm, u_TriplanarSharpness);
            baseColor *= SampleTriplanar(u_AlbedoMap, triP, weights, dFdx(triP), dFdy(triP));
        }
        else
        {
            vec2 uv = v_TexCoords * u_UVScale + u_UVOffset;
            baseColor *= texture(u_AlbedoMap, uv);
        }
    }

    vec3 diffuseLight = max(dot(N, normalize(-u_LightDir)), 0.0) * u_LightColor;

    int numPoints = min(u_PointLightCount, 16);
    for (int i = 0; i < numPoints; ++i)
    {
        vec3 lightPos = u_PointLights[i].positionRadius.xyz;
        float radius = u_PointLights[i].positionRadius.w;
        vec3 lightCol = u_PointLights[i].colorIntensity.rgb * u_PointLights[i].colorIntensity.w;

        vec3 L_vec = lightPos - v_FragPos;
        float dist2 = dot(L_vec, L_vec);
        if (dist2 > radius * radius) continue;

        vec3 L = L_vec * inversesqrt(max(dist2, 1e-8));
        float NdotL = max(dot(N, L), 0.0);
        if (NdotL <= 0.0) continue;

        diffuseLight += NdotL * lightCol * ComputeWindowedAttenuation(dist2, radius);
    }

    vec3 color = (u_AmbientColor + diffuseLight) * baseColor.rgb + (u_EmissiveColor * u_EmissiveIntensity);
    FragColor = vec4(color, 1.0);
}
