#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"
#include "Common/GrassCommon.glsl"

layout(binding = 21) uniform sampler2D u_SurfaceColorAO;

uniform float u_Time;
uniform vec2 u_WindDir;
uniform float u_WindStrength;
uniform float u_WindSpeed;
uniform bool u_AlignToNormal;
uniform float u_MeshHeight;
uniform float u_TiltRandomness;
uniform mat4 u_WorldToTerrain;
uniform vec3 u_TerrainDims;
uniform bool u_SurfaceReady;
uniform float u_GroundBlend;

out vec3 v_WorldPos;
out vec3 v_WorldNormal;
out vec2 v_UV;
out float v_Fade;
out float v_HeightGrad;
out float v_ColorVar;
flat out vec3 v_GroundColor;

void main()
{
    GrassVertexResult gv = EvaluateGrassVertex(
        b_Instances[gl_InstanceID], aPos, aNormal,
        u_AlignToNormal, u_MeshHeight, u_TiltRandomness,
        u_Time, u_WindDir, u_WindStrength, u_WindSpeed
    );

    v_WorldPos = gv.worldPos;
    v_WorldNormal = gv.worldNormal;
    v_UV = aTexCoords * u_GrassUVScale + u_GrassUVOffset;
    v_Fade = gv.fade;
    v_HeightGrad = gv.heightGrad;
    v_ColorVar = gv.colorVar;
    v_GroundColor = vec3(0.0);
    if (u_GroundBlend > 0.0 && u_SurfaceReady)
    {
        vec3 localBase = (u_WorldToTerrain * vec4(b_Instances[gl_InstanceID].posScaleY.xyz, 1.0)).xyz;
        vec2 terrainUV = clamp(localBase.xz / max(u_TerrainDims.xz, vec2(0.001)) + 0.5, 0.0, 1.0);
        v_GroundColor = textureLod(u_SurfaceColorAO, terrainUV, 1.0).rgb;
    }

    gl_Position = projection * view * vec4(v_WorldPos, 1.0);
}

#shader fragment
#version 460 core

out vec4 FragColor;

in vec3 v_WorldPos;
in vec3 v_WorldNormal;
in vec2 v_UV;
in float v_Fade;
in float v_HeightGrad;
in float v_ColorVar;
flat in vec3 v_GroundColor;

#include "Common/Camera.glsl"
#include "Common/Lights.glsl"
#include "Common/Constants.glsl"
#include "Common/PBR.glsl"
#include "Common/Shadows.glsl"
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D u_GrassAlbedo;
uniform vec4 u_GrassColor;
uniform bool u_UseAlbedoMap;
uniform float u_AlphaCutoff;
uniform vec4 u_BaseColor;
uniform vec4 u_TipColor;
uniform vec4 u_DryColor;
uniform float u_ColorRandomness;
uniform float u_AlbedoTintStrength;
uniform float u_Translucency;
uniform float u_GroundBlend;
uniform float u_GroundBlendHeight;
uniform bool u_SurfaceReady;
uniform float u_ClumpStrength;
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

    vec4 texCol = u_UseAlbedoMap ? texture(u_GrassAlbedo, v_UV) : vec4(1.0);
    texCol *= u_GrassColor;
    if (u_UseAlbedoMap && texCol.a < u_AlphaCutoff)
        discard;
    if (u_UseAlbedoMap && texCol.a < 0.99)
        texCol.rgb = min(texCol.rgb / max(texCol.a, 0.55), vec3(1.0));

    vec3 gradTint = mix(u_BaseColor.rgb, u_TipColor.rgb, v_HeightGrad);
    vec3 baseAlbedo = u_UseAlbedoMap ? (texCol.rgb * mix(vec3(1.0), gradTint, u_AlbedoTintStrength)) : gradTint * texCol.rgb;
    float patchNoise = 0.5 + 0.5 * sin(v_WorldPos.x * 0.17 + sin(v_WorldPos.z * 0.13)) * cos(v_WorldPos.z * 0.19);
    float colorMixSeed = clamp(mix(mix(v_ColorVar, patchNoise, 0.55), v_ColorVar, u_ClumpStrength), 0.0, 1.0);
    vec3 dryTarget = u_UseAlbedoMap ? (texCol.rgb * u_DryColor.rgb * 1.45) : u_DryColor.rgb * texCol.rgb;
    float dryBlend = smoothstep(0.35, 0.95, colorMixSeed) * u_ColorRandomness;
    vec3 albedo = mix(baseAlbedo, dryTarget, dryBlend);
    albedo *= (1.0 + (v_ColorVar - 0.5) * 0.40 * u_ColorRandomness);
    if (u_GroundBlend > 0.0 && u_SurfaceReady)
    {
        float gb = u_GroundBlend * (1.0 - smoothstep(0.0, max(0.01, u_GroundBlendHeight), v_HeightGrad));
        albedo = mix(albedo, v_GroundColor, gb);
    }
    vec3 albedoOverPI = albedo * INV_PI;

    vec3 Nmap = normalize(v_WorldNormal);

    const float roughness = 0.88;
    float rootAO = mix(0.58, 1.0, smoothstep(0.0, 0.7, v_HeightGrad));
    float screenAO = useSSAO ? texture(ssaoTexture, gl_FragCoord.xy / windowSize).r : 1.0;
    float ao = rootAO * mix(1.0, screenAO, 0.75);

    vec3 V = normalize(camPos - v_WorldPos);
    float rawNdotV = dot(Nmap, V);
    const vec3 F0 = vec3(0.04);
    vec3 Lo = vec3(0.0);

    if (hasDirectionalLight == 1)
    {
        vec3 L = normalize(-directionalLight.direction.xyz);
        float NdotL = max(dot(Nmap, L), 0.0);
        float wrapDiffuse = clamp((dot(Nmap, L) + 0.50) / 1.50, 0.0, 1.0);
        float vDotNegL = clamp(dot(V, -L), 0.0, 1.0);
        float translucency = (vDotNegL * vDotNegL * vDotNegL) * u_Translucency * v_HeightGrad;
        if (wrapDiffuse > 0.0 || translucency > 0.0)
        {
            vec3 halfVec = V + L;
            float halfLen = length(halfVec);
            vec3 H = (halfLen > 0.0001) ? (halfVec / halfLen) : Nmap;

            float NDF = DistributionGGX(Nmap, H, roughness);
            float G = GeometrySmith(Nmap, V, L, roughness);
            vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
            float horizonFade = smoothstep(0.0, 0.35, rawNdotV) * smoothstep(0.0, 0.25, NdotL);
            vec3 specular = ((NDF * G * F) / (4.0 * max(rawNdotV, 0.05) * max(NdotL, 0.05) + 0.0001)) * horizonFade;

            bool dirCast = directionalLight.direction.w > 0.5;
            float viewDepth = abs(view[0][2] * v_WorldPos.x + view[1][2] * v_WorldPos.y + view[2][2] * v_WorldPos.z + view[3][2]);
            float shadow = (dirCast && receiveShadows)
                ? calculateDirectionalShadow(shadowMap, v_WorldPos, Nmap, L, viewDepth, directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius)
                : 0.0;
            shadow *= 0.80;

            vec3 radiance = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.a;
            Lo += (1.0 - shadow) * (albedoOverPI * wrapDiffuse + albedo * translucency + specular * NdotL) * radiance;
        }
    }

    int numPoints = min(pointLightCount, MAX_POINT_LIGHTS);
    for (int i = 0; i < numPoints; ++i)
    {
        PointLight light = pointLights[i];
        vec3 L_vec = light.position.xyz - v_WorldPos;
        float dist2 = dot(L_vec, L_vec);
        if (dist2 > light.radius * light.radius) continue;

        vec3 L = L_vec * inversesqrt(max(dist2, 1e-8));
        float wrapDiffuse = clamp((dot(Nmap, L) + 0.3) / 1.3, 0.0, 1.0);
        if (wrapDiffuse <= 0.0) continue;

        float attenuation = ComputeWindowedAttenuation(dist2, light.radius);
        float shadow = (light.shadowIndex >= 0 && receiveShadows)
            ? calculatePointLightShadow(pointShadowMap, light.shadowIndex, v_WorldPos, light.position.xyz, light.radius, Nmap, light.shadowBias, light.blurRadius)
            : 0.0;
        shadow *= 0.80;

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
        Lo += (1.0 - shadow) * albedoOverPI * radiance * wrapDiffuse;
    }

    vec3 ambient = useIBL
        ? (texture(irradianceMap, Nmap).rgb * albedo * ao * iblIntensity)
        : (ambientColor * ambientIntensity * albedo * ao);

    FragColor = vec4(ambient + Lo, 1.0);
}
