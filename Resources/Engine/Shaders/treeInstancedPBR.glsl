#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"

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
uniform vec2 UVScale;
uniform vec2 UVOffset;

out vec3 v_WorldPos;
out vec3 v_WorldNormal;
out vec3 v_WorldTangent;
out vec2 v_UV;
out float v_Fade;

void main()
{
    TreeInstanceGPU inst = b_TreeInstances[u_InstanceOffset + uint(gl_InstanceID)];
    mat4 model = inst.model;
    v_Fade = inst.fadePad.x;

    vec4 worldPos = model * vec4(aPos, 1.0);
    mat3 m3 = mat3(model);
    vec3 N = normalize(transpose(inverse(m3)) * aNormal);
    vec3 T = normalize(m3 * aTangent);
    T = normalize(T - dot(T, N) * N);

    v_WorldPos = worldPos.xyz;
    v_WorldNormal = N;
    v_WorldTangent = T;
    v_UV = aTexCoords * UVScale + UVOffset;

    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 460 core

out vec4 FragColor;

in vec3 v_WorldPos;
in vec3 v_WorldNormal;
in vec3 v_WorldTangent;
in vec2 v_UV;
in float v_Fade;

#include "Common/Camera.glsl"
#include "Common/Lights.glsl"
#include "Common/Constants.glsl"
#include "Common/PBR.glsl"
#include "Common/Shadows.glsl"
#include "Common/ReflectionProbe.glsl"
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D albedoMap;
layout(binding = 1) uniform sampler2D normalMap;
layout(binding = 2) uniform sampler2D metallicMap;
layout(binding = 3) uniform sampler2D roughnessMap;
layout(binding = 4) uniform sampler2D aoMap;
layout(binding = 12) uniform sampler2D armMap;

uniform bool useAlbedoMap;
uniform bool useNormalMap;
uniform bool useMetallicMap;
uniform bool useRoughnessMap;
uniform bool useAOMap;
uniform bool useARMMap;

uniform vec4 albedoColor;
uniform float metallicValue;
uniform float roughnessValue;
uniform float aoValue;
uniform float normalScale;
uniform int transparencyMode;
uniform float alphaCutoff;
uniform bool receiveShadows;

uniform vec3 ambientColor;
uniform float ambientIntensity;

layout(binding = 6) uniform sampler2DArray shadowMap;
layout(binding = 7) uniform samplerCubeArray pointShadowMap;
layout(binding = 13) uniform sampler2DArray spotShadowMap;

layout(binding = 8) uniform samplerCube irradianceMap;
layout(binding = 9) uniform samplerCube prefilterMap;
layout(binding = 10) uniform sampler2D brdfLUT;

layout(binding = 11) uniform sampler2D ssaoTexture;
uniform bool useSSAO;

layout(binding = 17) uniform sampler2D contactShadowTexture;
uniform bool useContactShadows;

uniform bool useIBL;
uniform float iblIntensity;

void main()
{
    if (v_Fade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_Fade)
        discard;

    vec4 albTex = useAlbedoMap ? texture(albedoMap, v_UV) : vec4(1.0);
    vec4 fullAlbedo = albTex * albedoColor;
    if (transparencyMode > 0)
    {
        if (fullAlbedo.a < alphaCutoff)
            discard;
    }

    vec3 albedo = fullAlbedo.rgb;
    vec3 N = normalize(v_WorldNormal);
    vec3 T = normalize(v_WorldTangent);
    if (!gl_FrontFacing)
    {
        N = -N;
        T = -T;
    }
    vec3 B = normalize(cross(N, T));

    vec3 Nmap = N;
    if (useNormalMap)
    {
        vec2 rg = (texture(normalMap, v_UV).rg * 2.0 - 1.0) * normalScale;
        float nz = sqrt(max(0.0, 1.0 - dot(rg, rg)));
        Nmap = normalize(mat3(T, B, N) * normalize(vec3(rg, nz)));
    }

    float matAO = aoValue;
    float roughTex = 1.0;
    float metallic = metallicValue;

    if (useARMMap)
    {
        vec3 arm = texture(armMap, v_UV).rgb;
        matAO = useAOMap ? texture(aoMap, v_UV).r : (arm.r * aoValue);
        roughTex = arm.g;
        metallic = arm.b * metallicValue;
    }
    else
    {
        if (useRoughnessMap) roughTex = texture(roughnessMap, v_UV).r;
        if (useMetallicMap)  metallic = texture(metallicMap, v_UV).r;
        if (useAOMap)        matAO = texture(aoMap, v_UV).r;
    }

    float roughness = clamp(roughnessValue * roughTex, 0.04, 1.0);
    float screenAO = useSSAO ? texture(ssaoTexture, gl_FragCoord.xy / windowSize).r : 1.0;
    float ao = matAO * screenAO;

    vec3 V = normalize(camPos - v_WorldPos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 Lo = vec3(0.0);

    if (hasDirectionalLight == 1)
    {
        vec3 L = normalize(-directionalLight.direction.xyz);
        float NdotL = dot(Nmap, L);
        if (NdotL > 0.0)
        {
            vec3 H = normalize(V + L);
            float NDF = DistributionGGX(Nmap, H, roughness);
            float G = GeometrySmith(Nmap, V, L, roughness);
            vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
            vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
            vec3 specular = (NDF * G * F) / (4.0 * max(dot(Nmap, V), 0.0) * NdotL + 0.0001);

            bool dirCast = directionalLight.direction.w > 0.5;
            float viewDepth = abs((view * vec4(v_WorldPos, 1.0)).z);
            float shadow = (dirCast && receiveShadows) ?
                calculateDirectionalShadow(shadowMap, v_WorldPos, Nmap, L, viewDepth, directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius) : 0.0;

            if (useContactShadows && receiveShadows)
                shadow = max(shadow, texture(contactShadowTexture, gl_FragCoord.xy / windowSize).r);

            vec3 radiance = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.a;
            Lo += (1.0 - shadow) * (kD * albedo / PI + specular) * radiance * NdotL;
        }
    }

    for (int i = 0; i < pointLightCount; ++i)
    {
        PointLight light = pointLights[i];
        vec3 L_vec = light.position.xyz - v_WorldPos;
        float dist2 = dot(L_vec, L_vec);
        float radius2 = light.radius * light.radius;
        if (dist2 > radius2) continue;

        float dist = sqrt(dist2);
        vec3 L = L_vec / dist;
        float NdotL = dot(Nmap, L);
        if (NdotL <= 0.0) continue;

        vec3 H = normalize(V + L);
        float num = clamp(1.0 - (dist2 / radius2) * (dist2 / radius2), 0.0, 1.0);
        float attenuation = (num * num) / (dist2 + 1.0);

        float NDF = DistributionGGX(Nmap, H, roughness);
        float G = GeometrySmith(Nmap, V, L, roughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
        vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
        vec3 specular = (NDF * G * F) / (4.0 * max(dot(Nmap, V), 0.0) * NdotL + 0.0001);

        bool ptCast = light.shadowIndex >= 0;
        float shadow = (ptCast && receiveShadows) ?
            calculatePointLightShadow(pointShadowMap, light.shadowIndex, v_WorldPos, light.position.xyz, light.radius, Nmap, light.shadowBias, light.blurRadius) : 0.0;

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
        Lo += (1.0 - shadow) * (kD * albedo / PI + specular) * radiance * NdotL;
    }

    for (int i = 0; i < spotLightCount; ++i)
    {
        SpotLight light = spotLights[i];
        vec3 L_vec = light.position.xyz - v_WorldPos;
        float dist2 = dot(L_vec, L_vec);
        float radius2 = light.position.w * light.position.w;
        if (dist2 > radius2) continue;

        float dist = sqrt(dist2);
        vec3 L = L_vec / dist;
        float theta = dot(L, normalize(-light.direction.xyz));
        if (theta < light.cutoffs.y) continue;

        float NdotL = dot(Nmap, L);
        if (NdotL <= 0.0) continue;

        float spotFactor = clamp((theta - light.cutoffs.y) / max(0.0001, light.cutoffs.x - light.cutoffs.y), 0.0, 1.0);
        float num = clamp(1.0 - (dist2 / radius2) * (dist2 / radius2), 0.0, 1.0);
        float attenuation = (num * num) / (dist2 + 1.0) * spotFactor;

        vec3 H = normalize(V + L);
        float NDF = DistributionGGX(Nmap, H, roughness);
        float G = GeometrySmith(Nmap, V, L, roughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
        vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
        vec3 specular = (NDF * G * F) / (4.0 * max(dot(Nmap, V), 0.0) * NdotL + 0.0001);

        int sIndex = int(light.direction.w);
        float shadow = (sIndex >= 0 && receiveShadows) ?
            calculateSpotLightShadow(spotShadowMap, sIndex, v_WorldPos, light.lightSpaceMatrix, Nmap, light.cutoffs.z, light.cutoffs.w) : 0.0;

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
        Lo += (1.0 - shadow) * (kD * albedo / PI + specular) * radiance * NdotL;
    }

    vec3 ambient;
    vec3 R = normalize(reflect(-V, Nmap));
    float NdotV = max(dot(Nmap, V), 0.0);
    vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec2 brdf = texture(brdfLUT, vec2(NdotV, roughness)).rg;

    if (useIBL)
    {
        vec3 irradiance = texture(irradianceMap, Nmap).rgb;
        vec3 skyPref = textureLod(prefilterMap, R, roughness * 7.0).rgb;
        vec3 prefCol = EvaluateReflectionProbes(v_WorldPos, Nmap, V, roughness, skyPref);
        ambient = (kD * irradiance * albedo + prefCol * (F * brdf.x + brdf.y)) * ao * iblIntensity;
    }
    else
    {
        vec3 prefCol = EvaluateReflectionProbes(v_WorldPos, Nmap, V, roughness, vec3(0.0));
        ambient = (kD * ambientColor * ambientIntensity * albedo + prefCol * (F * brdf.x + brdf.y)) * ao;
    }

    FragColor = vec4(ambient + Lo, 1.0);
}
