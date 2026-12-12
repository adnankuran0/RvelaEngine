#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"

struct GrassInstanceGPU
{
    vec4 posScaleY;
    vec4 rotScaleXZFade;
    vec4 terrainNormalPad;
};

layout(std430, binding = 4) readonly buffer GrassInstanceBuffer
{
    GrassInstanceGPU b_Instances[];
};

uniform float u_Time;
uniform vec2 u_WindDir;
uniform float u_WindStrength;
uniform float u_WindSpeed;
uniform bool u_AlignToNormal;
uniform float u_MeshHeight;
uniform float u_TiltRandomness;

out vec3 v_WorldPos;
out vec3 v_WorldNormal;
out vec2 v_UV;
out float v_Fade;
out float v_HeightGrad;
out float v_ColorVar;

void main()
{
    GrassInstanceGPU inst = b_Instances[gl_InstanceID];
    vec3 basePos = inst.posScaleY.xyz;
    float scaleY = inst.posScaleY.w;
    float yaw = inst.rotScaleXZFade.x;
    float scaleXZ = inst.rotScaleXZFade.y;
    v_Fade = inst.rotScaleXZFade.z;
    float phase = inst.rotScaleXZFade.w;
    vec3 terrainN = normalize(inst.terrainNormalPad.xyz);

    float cy = cos(yaw);
    float sy = sin(yaw);
    mat3 rotY = mat3(
        vec3( cy, 0.0, sy),
        vec3(0.0, 1.0, 0.0),
        vec3(-sy, 0.0, cy)
    );

    mat3 alignMat = mat3(1.0);
    if (u_AlignToNormal)
    {
        vec3 up = terrainN;
        vec3 refAxis = abs(up.z) < 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec3 right = normalize(cross(refAxis, up));
        vec3 fwd = cross(up, right);
        alignMat = mat3(right, up, fwd);
    }

    vec3 scaledLocal = vec3(aPos.x * scaleXZ, aPos.y * scaleY, aPos.z * scaleXZ);
    float hFactor = clamp(aPos.y / max(0.05, u_MeshHeight), 0.0, 1.0);
    float bendWeight = hFactor * hFactor;

    vec2 tiltXZ = vec2(sin(phase * 1.73), cos(phase * 2.19)) * (u_TiltRandomness * 0.55 * hFactor * scaleY);
    vec3 worldOffset = alignMat * (rotY * scaledLocal + vec3(tiltXZ.x, -length(tiltXZ) * 0.22 * hFactor, tiltXZ.y));

    float wave = sin(u_Time * u_WindSpeed + dot(basePos.xz, u_WindDir) * 0.45 + phase)
               + 0.45 * sin(u_Time * u_WindSpeed * 2.1 + basePos.x * 1.1 - phase);
    vec2 windDisp = u_WindDir * (wave * u_WindStrength * bendWeight * scaleY);
    worldOffset.xz += windDisp;
    worldOffset.y -= length(windDisp) * 0.25 * bendWeight;

    v_WorldPos = basePos + worldOffset;
    vec3 bladeNormal = normalize(alignMat * (rotY * aNormal));
    v_WorldNormal = normalize(mix(terrainN, vec3(0.0, 1.0, 0.0), 0.20) + bladeNormal * 0.12);
    v_UV = aTexCoords;
    v_HeightGrad = hFactor;
    v_ColorVar = inst.terrainNormalPad.w;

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

#include "Common/Camera.glsl"
#include "Common/Lights.glsl"
#include "Common/Constants.glsl"
#include "Common/PBR.glsl"
#include "Common/Shadows.glsl"
#include "Common/ReflectionProbe.glsl"
#include "Common/Dither.glsl"

layout(binding = 0) uniform sampler2D u_GrassAlbedo;
uniform bool u_UseAlbedoMap;
uniform float u_AlphaCutoff;
uniform vec4 u_BaseColor;
uniform vec4 u_TipColor;
uniform vec4 u_DryColor;
uniform float u_ColorRandomness;
uniform float u_AlbedoTintStrength;
uniform float u_Translucency;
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
    if (u_UseAlbedoMap && texCol.a < u_AlphaCutoff)
        discard;
    if (u_UseAlbedoMap && texCol.a < 0.99)
        texCol.rgb = min(texCol.rgb / max(texCol.a, 0.55), vec3(1.0));

    vec3 gradTint = mix(u_BaseColor.rgb, u_TipColor.rgb, v_HeightGrad);
    vec3 baseAlbedo = u_UseAlbedoMap ? (texCol.rgb * mix(vec3(1.0), gradTint, u_AlbedoTintStrength)) : gradTint;
    float patchNoise = 0.5 + 0.5 * sin(v_WorldPos.x * 0.17 + sin(v_WorldPos.z * 0.13)) * cos(v_WorldPos.z * 0.19);
    float colorMixSeed = clamp(mix(v_ColorVar, patchNoise, 0.55), 0.0, 1.0);
    vec3 dryTarget = u_UseAlbedoMap ? (texCol.rgb * u_DryColor.rgb * 1.45) : u_DryColor.rgb;
    float dryBlend = smoothstep(0.35, 0.95, colorMixSeed) * u_ColorRandomness;
    vec3 albedo = mix(baseAlbedo, dryTarget, dryBlend);
    albedo *= (1.0 + (v_ColorVar - 0.5) * 0.40 * u_ColorRandomness);

    vec3 Nmap = normalize(v_WorldNormal);

    float roughness = 0.88;
    float metallic = 0.0;
    float rootAO = mix(0.58, 1.0, smoothstep(0.0, 0.7, v_HeightGrad));
    float screenAO = useSSAO ? texture(ssaoTexture, gl_FragCoord.xy / windowSize).r : 1.0;
    float ao = rootAO * mix(1.0, screenAO, 0.75);

    vec3 V = normalize(camPos - v_WorldPos);
    float rawNdotV = dot(Nmap, V);
    vec3 F0 = vec3(0.04);
    vec3 Lo = vec3(0.0);

    if (hasDirectionalLight == 1)
    {
        vec3 L = normalize(-directionalLight.direction.xyz);
        float NdotL = max(dot(Nmap, L), 0.0);
        float wrapDiffuse = clamp((dot(Nmap, L) + 0.50) / 1.50, 0.0, 1.0);
        float translucency = pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * u_Translucency * v_HeightGrad;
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
            float viewDepth = abs((view * vec4(v_WorldPos, 1.0)).z);
            float shadow = (dirCast && receiveShadows) ?
                calculateDirectionalShadow(shadowMap, v_WorldPos, Nmap, L, viewDepth, directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius) : 0.0;
            shadow *= 0.80;

            vec3 radiance = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.a;
            Lo += (1.0 - shadow) * ((albedo / PI) * wrapDiffuse + albedo * translucency + specular * NdotL) * radiance;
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
        float wrapDiffuse = clamp((dot(Nmap, L) + 0.3) / 1.3, 0.0, 1.0);
        if (wrapDiffuse <= 0.0) continue;

        float num = clamp(1.0 - (dist2 / radius2) * (dist2 / radius2), 0.0, 1.0);
        float attenuation = (num * num) / (dist2 + 1.0);

        float shadow = (light.shadowIndex >= 0 && receiveShadows) ?
            calculatePointLightShadow(pointShadowMap, light.shadowIndex, v_WorldPos, light.position.xyz, light.radius, Nmap, light.shadowBias, light.blurRadius) : 0.0;
        shadow *= 0.80;

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
        Lo += (1.0 - shadow) * (albedo / PI) * radiance * wrapDiffuse;
    }

    vec3 ambient;
    if (useIBL)
    {
        vec3 irradiance = texture(irradianceMap, Nmap).rgb;
        ambient = irradiance * albedo * ao * iblIntensity;
    }
    else
    {
        ambient = ambientColor * ambientIntensity * albedo * ao;
    }

    FragColor = vec4(ambient + Lo, 1.0);
}
