#shader vertex
#version 460 core

layout(location = 0) in vec3 aGridPos;
layout(location = 1) in vec4 aNodeOffsetScale;
layout(location = 2) in vec2 aNodeMorph;

#include "Common/Camera.glsl"
#include "Common/TerrainCommon.glsl"

out vec3 v_WorldPos;
out vec2 v_TerrainUV;

void main()
{
    TerrainVertexOutput tv = EvaluateCDLODVertex(aGridPos, aNodeOffsetScale, aNodeMorph);
    v_WorldPos = tv.worldPos.xyz;
    v_TerrainUV = tv.terrainUV;
    gl_Position = projection * view * tv.worldPos;
}

#shader fragment
#version 460 core
layout(early_fragment_tests) in;

out vec4 FragColor;

in vec3 v_WorldPos;
in vec2 v_TerrainUV;

#include "Common/Camera.glsl"
#include "Common/Lights.glsl"
#include "Common/Constants.glsl"
#include "Common/PBR.glsl"
#include "Common/Shadows.glsl"
#include "Common/ReflectionProbe.glsl"
#include "Common/TerrainSurface.glsl"

uniform vec3 ambientColor;
uniform float ambientIntensity;
uniform bool receiveShadows;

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

uniform bool u_UseTerrainGBuffer = false;
layout(binding = 16) uniform sampler2D u_EngineNormalTexture;
layout(binding = 19) uniform sampler2D u_GBufferRoughness;
layout(binding = 20) uniform sampler2D u_GBufferMetallic;

uniform bool u_ShowBrushRing;
uniform vec3 u_BrushWorldPos;
uniform float u_BrushRadius;
uniform float u_BrushFalloff;
uniform vec4 u_BrushColor;

float SampleScreenSSAO()
{
    if (!useSSAO) return 1.0;
    vec2 screenUV = gl_FragCoord.xy / windowSize;
    return texture(ssaoTexture, screenUV).r;
}

void main()
{
    if (IsTerrainHole(v_TerrainUV))
        discard;

    vec3 geomN, geomT, geomB;
    ComputeTerrainGeometryFrame(v_TerrainUV, geomN, geomT, geomB);

    float distToCam = distance(camPos, v_WorldPos);
    TerrainSurfaceSample surf = EvaluateTerrainLayers(v_TerrainUV, v_WorldPos, geomN, geomT, geomB, distToCam, u_UseTerrainGBuffer);

    vec3 albedo = surf.albedo;
    vec3 Nmap = surf.worldNormal;
    float roughness = surf.roughness;
    float metallic = surf.metallic;
    if (u_UseTerrainGBuffer)
    {
        vec2 gUV = gl_FragCoord.xy / windowSize;
        vec3 viewN = texture(u_EngineNormalTexture, gUV).rgb;
        Nmap = normalize(mat3(invView) * viewN);
        roughness = texture(u_GBufferRoughness, gUV).r;
        metallic = texture(u_GBufferMetallic, gUV).r;
    }
    float ao = surf.ao * SampleScreenSSAO();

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

            vec3 kS = F;
            vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);

            vec3 numerator = NDF * G * F;
            float denominator = 4.0 * max(dot(Nmap, V), 0.0) * NdotL + 0.0001;
            vec3 specular = numerator / denominator;

            bool dirCastShadows = directionalLight.direction.w > 0.5;
            float viewDepth = abs((view * vec4(v_WorldPos, 1.0)).z);
            float shadow = (dirCastShadows && receiveShadows) ?
                calculateDirectionalShadow(shadowMap, v_WorldPos, Nmap, L, viewDepth, directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius) : 0.0;

            if (useContactShadows && receiveShadows)
            {
                vec2 screenUV = gl_FragCoord.xy / windowSize;
                float contactShadow = texture(contactShadowTexture, screenUV).r;
                shadow = max(shadow, contactShadow);
            }

            vec3 lightColor = directionalLight.colorIntensity.rgb;
            float lightIntensity = directionalLight.colorIntensity.a;
            Lo += (1.0 - shadow) * (kD * albedo / PI + specular) * lightColor * lightIntensity * NdotL;
        }
    }

    for (int i = 0; i < pointLightCount; ++i)
    {
        PointLight light = pointLights[i];
        vec3 L_vec = light.position.xyz - v_WorldPos;
        float dist2 = dot(L_vec, L_vec);
        float radius2 = light.radius * light.radius;
        if (dist2 > radius2) continue;

        float distance = sqrt(dist2);
        vec3 L = L_vec / distance;
        float NdotL = dot(Nmap, L);
        if (NdotL <= 0.0) continue;

        vec3 H = normalize(V + L);
        float num = clamp(1.0 - (dist2 / radius2) * (dist2 / radius2), 0.0, 1.0);
        float attenuation = (num * num) / (dist2 + 1.0);

        float NDF = DistributionGGX(Nmap, H, roughness);
        float G = GeometrySmith(Nmap, V, L, roughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

        vec3 kS = F;
        vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);

        vec3 numerator = NDF * G * F;
        float denominator = 4.0 * max(dot(Nmap, V), 0.0) * NdotL + 0.0001;
        vec3 specular = numerator / denominator;

        bool ptCastShadows = light.shadowIndex >= 0;
        float shadow = (ptCastShadows && receiveShadows) ?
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

        float distance = sqrt(dist2);
        vec3 L = L_vec / distance;

        float theta = dot(L, normalize(-light.direction.xyz));
        float innerCutoff = light.cutoffs.x;
        float outerCutoff = light.cutoffs.y;
        if (theta < outerCutoff) continue;

        float NdotL = dot(Nmap, L);
        if (NdotL <= 0.0) continue;

        float epsilon = innerCutoff - outerCutoff;
        float spotFactor = clamp((theta - outerCutoff) / max(0.0001, epsilon), 0.0, 1.0);
        float num = clamp(1.0 - (dist2 / radius2) * (dist2 / radius2), 0.0, 1.0);
        float attenuation = (num * num) / (dist2 + 1.0) * spotFactor;

        vec3 H = normalize(V + L);
        float NDF = DistributionGGX(Nmap, H, roughness);
        float G = GeometrySmith(Nmap, V, L, roughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

        vec3 kS = F;
        vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);

        vec3 numerator = NDF * G * F;
        float denominator = 4.0 * max(dot(Nmap, V), 0.0) * NdotL + 0.0001;
        vec3 specular = numerator / denominator;

        int sIndex = int(light.direction.w);
        float shadow = (sIndex >= 0 && receiveShadows) ?
            calculateSpotLightShadow(spotShadowMap, sIndex, v_WorldPos, light.lightSpaceMatrix, Nmap, light.cutoffs.z, light.cutoffs.w) : 0.0;

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
        Lo += (1.0 - shadow) * (kD * albedo / PI + specular) * radiance * NdotL;
    }

    vec3 ambient = vec3(0.0);
    vec3 R = normalize(reflect(-V, Nmap));
    float NdotV = max(dot(Nmap, V), 0.0);
    vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);
    vec2 brdf = texture(brdfLUT, vec2(NdotV, roughness)).rg;

    if (useIBL)
    {
        vec3 irradiance = texture(irradianceMap, Nmap).rgb;
        float lod = roughness * 7.0;
        vec3 skyboxPrefiltered = textureLod(prefilterMap, R, lod).rgb;
        vec3 prefilteredColor = EvaluateReflectionProbes(v_WorldPos, Nmap, V, roughness, skyboxPrefiltered);
        vec3 diffuse = irradiance * albedo;
        vec3 specular = prefilteredColor * (F * brdf.x + brdf.y);
        ambient = (kD * diffuse + specular) * ao * iblIntensity;
    }
    else
    {
        vec3 diffuse = ambientColor * ambientIntensity * albedo;
        vec3 prefilteredColor = EvaluateReflectionProbes(v_WorldPos, Nmap, V, roughness, vec3(0.0));
        vec3 specular = prefilteredColor * (F * brdf.x + brdf.y);
        ambient = (kD * diffuse + specular) * ao;
    }

    vec3 finalColor = ambient + Lo;

    if (u_ShowBrushRing && u_BrushRadius > 0.01)
    {
        float d = length(v_WorldPos.xz - u_BrushWorldPos.xz);
        if (d <= u_BrushRadius * 1.05)
        {
            float ringThickness = max(0.04, u_BrushRadius * 0.025);
            float outerRing = 1.0 - smoothstep(0.0, ringThickness, abs(d - u_BrushRadius));
            float innerRadius = u_BrushRadius * clamp(1.0 - u_BrushFalloff, 0.05, 0.95);
            float innerRing = (1.0 - smoothstep(0.0, ringThickness * 0.85, abs(d - innerRadius))) * 0.55;
            float fillAlpha = (d < u_BrushRadius) ? (1.0 - d / u_BrushRadius) * 0.12 : 0.0;
            float alphaOverlay = clamp(max(outerRing, innerRing) * u_BrushColor.a + fillAlpha, 0.0, 0.9);
            finalColor = mix(finalColor, u_BrushColor.rgb, alphaOverlay);
        }
    }

    FragColor = vec4(finalColor, 1.0);
}
