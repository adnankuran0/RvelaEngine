#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"

struct ParticleInstanceData
{
    vec4 positionAndScale;
    vec4 color;
    vec4 rotationAndCustom;
};

layout(std430, binding = 0) readonly buffer InstanceBuffer
{
    ParticleInstanceData instances[];
};

uniform int instanceOffset;
uniform int billboardMode;

uniform vec2 UVScale;
uniform vec2 UVOffset;

out vec2 TexCoords;
out vec4 ParticleColor;
out vec3 FragPos;
out vec3 Normal;

void main()
{
    ParticleInstanceData data = instances[gl_InstanceID + instanceOffset];

    vec3 instPos = data.positionAndScale.xyz;
    float scale = data.positionAndScale.w;
    float rot = data.rotationAndCustom.x;

    ParticleColor = data.color;
    TexCoords = (aTexCoords * UVScale) + UVOffset;

    vec3 vertexPos;
    vec3 N = aNormal;
    float cosRot = cos(rot);
    float sinRot = sin(rot);

    if (billboardMode == 1)
    {
        vec3 camRight   = vec3(view[0][0], view[1][0], view[2][0]);
        vec3 camUp      = vec3(view[0][1], view[1][1], view[2][1]);
        vec3 camForward = vec3(view[0][2], view[1][2], view[2][2]);

        vec3 right = camRight * cosRot - camUp * sinRot;
        vec3 up    = camRight * sinRot + camUp * cosRot;

        vertexPos = instPos + (right * aPos.x + up * aPos.y + camForward * aPos.z) * scale;
        vec3 toCam = camPos - instPos;
        N = (dot(toCam, toCam) > 1e-6) ? normalize(toCam) : camForward;
    }
    else if (billboardMode == 2)
    {
        vec3 look = camPos - instPos;
        look.y = 0.0;
        look = (dot(look, look) > 1e-8) ? normalize(look) : vec3(0.0, 0.0, 1.0);

        vec3 up = vec3(0.0, 1.0, 0.0);
        vec3 right = normalize(cross(up, look));

        vec3 finalRight = right * cosRot - up * sinRot;
        vec3 finalUp    = right * sinRot + up * cosRot;

        vertexPos = instPos + (finalRight * aPos.x + finalUp * aPos.y + look * aPos.z) * scale;
        N = look;
    }
    else
    {
        vec3 rotatedPos = vec3(
            aPos.x * cosRot - aPos.y * sinRot,
            aPos.x * sinRot + aPos.y * cosRot,
            aPos.z
        );
        vertexPos = instPos + (rotatedPos * scale);
    }

    FragPos = vertexPos;
    Normal = N;

    gl_Position = projection * view * vec4(vertexPos, 1.0);
}

#shader fragment
#version 460 core

out vec4 FragColor;

in vec2 TexCoords;
in vec4 ParticleColor;
in vec3 FragPos;
in vec3 Normal;

#include "Common/Camera.glsl"
#include "Common/Lights.glsl"
#include "Common/PBR.glsl"
#include "Common/Shadows.glsl"

layout(binding = 0) uniform sampler2D albedoMap;
layout(binding = 6) uniform sampler2DArray shadowMap;
layout(binding = 7) uniform samplerCubeArray pointShadowMap;
uniform bool receiveShadows;

uniform bool useAlbedoMap;
uniform vec4 albedoColor;

uniform vec3 emmisiveColor;
uniform float emmisiveIntensity;

uniform int transparencyMode;
uniform float alphaCutoff;

uniform int shadingMode;
uniform vec3 ambientColor;
uniform float ambientIntensity;

void main()
{
    vec4 texColor = useAlbedoMap ? texture(albedoMap, TexCoords) : vec4(1.0);
    vec4 finalColor = texColor * albedoColor * ParticleColor;

    float alpha = finalColor.a;
    float camDist = length(FragPos - camPos);
    alpha *= clamp((camDist - nearPlane) * 2.0, 0.0, 1.0);

    if (transparencyMode == 0)
    {
        alpha = 1.0;
    }
    else if (transparencyMode == 2 || transparencyMode == 3)
    {
        if (alpha < alphaCutoff) discard;
        alpha = 1.0;
    }

    if (alpha < 0.01)
        discard;

    vec3 albedo = finalColor.rgb;
    vec3 resultRGB = albedo;

    if (shadingMode == 0)
    {
        vec3 N = normalize(Normal);
        if (!gl_FrontFacing) N = -N;

        vec3 ambient = ambientColor * ambientIntensity * albedo;
        vec3 Lo = vec3(0.0);

        if (hasDirectionalLight == 1)
        {
            vec3 L = normalize(-directionalLight.direction.xyz);
            float NdotL = clamp(dot(N, L) * 0.4 + 0.6, 0.0, 1.0);

            bool castShadows = directionalLight.direction.w > 0.5;
            float viewDepth = abs(view[0][2] * FragPos.x + view[1][2] * FragPos.y + view[2][2] * FragPos.z + view[3][2]);
            float shadow = (castShadows && receiveShadows)
                ? calculateDirectionalShadow(shadowMap, FragPos, N, L, viewDepth, directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius)
                : 0.0;

            vec3 radiance = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.a;
            Lo += (1.0 - shadow) * albedo * radiance * NdotL;
        }

        int numPoints = min(pointLightCount, MAX_POINT_LIGHTS);
        for (int i = 0; i < numPoints; ++i)
        {
            PointLight light = pointLights[i];
            vec3 L_vec = light.position.xyz - FragPos;
            float dist2 = dot(L_vec, L_vec);
            float radius2 = light.radius * light.radius;
            if (dist2 > radius2) continue;

            vec3 L = L_vec * inversesqrt(max(dist2, 1e-8));
            float attenuation = ComputeWindowedAttenuation(dist2, light.radius);
            float NdotL = clamp(dot(N, L) * 0.4 + 0.6, 0.0, 1.0);

            float shadow = (light.shadowIndex >= 0 && receiveShadows)
                ? calculatePointLightShadow(pointShadowMap, light.shadowIndex, FragPos, light.position.xyz, light.radius, N, light.shadowBias, light.blurRadius)
                : 0.0;

            vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
            Lo += (1.0 - shadow) * albedo * radiance * NdotL;
        }

        resultRGB = ambient + Lo;
    }

    resultRGB += (emmisiveColor * emmisiveIntensity);
    FragColor = vec4(resultRGB, alpha);
}
