#ifndef LIGHTING_GLSL
#define LIGHTING_GLSL

#include "Constants.glsl"
#include "PBR.glsl"
#include "Shadows.glsl"
#include "ReflectionProbe.glsl"

vec3 EvaluateDirectPBRLighting(
    vec3 worldPos,
    vec3 N,
    vec3 V,
    vec3 albedo,
    float metallic,
    float roughness,
    vec3 F0,
    float specScale,
    float viewDepth,
    bool doReceiveShadows,
    float extraDirShadow,
    sampler2DArray dirShadowMap,
    samplerCubeArray ptShadowMap,
    sampler2DArray spShadowMap)
{
    float NdotV = max(dot(N, V), 0.0);
    float G_V = GeometrySchlickGGX(NdotV, roughness);
    vec3 albedoOverPI = albedo * INV_PI;
    vec3 Lo = vec3(0.0);

    if (hasDirectionalLight == 1)
    {
        vec3 L = normalize(-directionalLight.direction.xyz);
        float NdotL = dot(N, L);
        if (NdotL > 0.0)
        {
            bool castShadows = directionalLight.direction.w > 0.5;
            float shadow = (castShadows && doReceiveShadows)
                ? calculateDirectionalShadow(
                    dirShadowMap, worldPos, N, L, viewDepth,
                    directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius)
                : 0.0;
            shadow = max(shadow, extraDirShadow);

            vec3 radiance = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.a;
            Lo += (1.0 - shadow) * EvaluateCookTorranceBRDF(N, V, L, NdotV, NdotL, G_V, albedoOverPI, F0, roughness, metallic, specScale) * radiance;
        }
    }

    int numPoints = min(pointLightCount, MAX_POINT_LIGHTS);
    for (int i = 0; i < numPoints; ++i)
    {
        PointLight light = pointLights[i];
        vec3 toLight = light.position.xyz - worldPos;
        float dist2 = dot(toLight, toLight);
        float radius2 = light.radius * light.radius;
        if (dist2 > radius2)
            continue;

        float invDist = inversesqrt(max(dist2, 1e-8));
        vec3 L = toLight * invDist;
        float NdotL = dot(N, L);
        if (NdotL <= 0.0)
            continue;

        float attenuation = ComputeWindowedAttenuation(dist2, light.radius);
        float shadow = (light.shadowIndex >= 0 && doReceiveShadows)
            ? calculatePointLightShadow(
                ptShadowMap, light.shadowIndex, worldPos,
                light.position.xyz, light.radius, N,
                light.shadowBias, light.blurRadius)
            : 0.0;

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
        Lo += (1.0 - shadow) * EvaluateCookTorranceBRDF(N, V, L, NdotV, NdotL, G_V, albedoOverPI, F0, roughness, metallic, specScale) * radiance;
    }

    int numSpots = min(spotLightCount, MAX_SPOT_LIGHTS);
    for (int i = 0; i < numSpots; ++i)
    {
        SpotLight light = spotLights[i];
        vec3 toLight = light.position.xyz - worldPos;
        float dist2 = dot(toLight, toLight);
        float radius = light.position.w;
        float radius2 = radius * radius;
        if (dist2 > radius2)
            continue;

        float invDist = inversesqrt(max(dist2, 1e-8));
        vec3 L = toLight * invDist;
        float theta = dot(L, normalize(-light.direction.xyz));
        float innerCutoff = light.cutoffs.x;
        float outerCutoff = light.cutoffs.y;
        if (theta < outerCutoff)
            continue;

        float NdotL = dot(N, L);
        if (NdotL <= 0.0)
            continue;

        float spotFactor = clamp((theta - outerCutoff) / max(0.0001, innerCutoff - outerCutoff), 0.0, 1.0);
        float attenuation = ComputeWindowedAttenuation(dist2, radius) * spotFactor;

        int sIndex = int(light.direction.w);
        float shadow = (sIndex >= 0 && doReceiveShadows)
            ? calculateSpotLightShadow(
                spShadowMap, sIndex, worldPos,
                light.lightSpaceMatrix, N,
                light.cutoffs.z, light.cutoffs.w)
            : 0.0;

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
        Lo += (1.0 - shadow) * EvaluateCookTorranceBRDF(N, V, L, NdotV, NdotL, G_V, albedoOverPI, F0, roughness, metallic, specScale) * radiance;
    }

    return Lo;
}

vec3 EvaluateAmbientIBL(
    vec3 worldPos,
    vec3 N,
    vec3 V,
    vec3 albedo,
    float metallic,
    float roughness,
    vec3 F0,
    float specScale,
    float ao,
    bool doUseIBL,
    float iblInt,
    vec3 ambColor,
    float ambIntensity,
    samplerCube irrMap,
    samplerCube prefMap,
    sampler2D brdfLutTex)
{
    vec3 R = reflect(-V, N);
    float NdotV = max(dot(N, V), 0.0);
    vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kD = (1.0 - F) * (1.0 - metallic);
    vec2 brdf = texture(brdfLutTex, vec2(NdotV, roughness)).rg;

    if (doUseIBL)
    {
        vec3 irradiance = texture(irrMap, N).rgb;
        vec3 skyboxPrefiltered = textureLod(prefMap, R, roughness * 7.0).rgb;
        vec3 prefilteredColor = EvaluateReflectionProbes(worldPos, N, V, roughness, skyboxPrefiltered);
        vec3 diffuse = irradiance * albedo;
        vec3 specular = prefilteredColor * (F * brdf.x + brdf.y) * specScale;
        return (kD * diffuse + specular) * ao * iblInt;
    }

    vec3 diffuse = ambColor * ambIntensity * albedo;
    vec3 prefilteredColor = EvaluateReflectionProbes(worldPos, N, V, roughness, vec3(0.0));
    vec3 specular = prefilteredColor * (F * brdf.x + brdf.y) * specScale;
    return (kD * diffuse + specular) * ao;
}

float ToonLightRamp(float cosine, float threshold, float feather, int lightSteps)
{
    if (lightSteps <= 2)
        return smoothstep(threshold - feather, threshold + feather, cosine);

    int transitions = lightSteps - 1;
    float span = min(0.6, 2.0 * (1.0 - abs(threshold)));
    float spacing = span / float(transitions - 1);
    float ramp = 0.0;
    for (int i = 0; i < transitions; ++i)
    {
        float edge = threshold - 0.5 * span + float(i) * spacing;
        ramp += smoothstep(edge - feather, edge + feather, cosine);
    }
    return ramp / float(transitions);
}

vec3 EvaluateDirectToonLighting(
    vec3 worldPos,
    vec3 N,
    vec3 V,
    vec3 albedo,
    float roughness,
    vec3 shadeColor,
    float threshold,
    float smoothness,
    float specStrength,
    vec3 rimColor,
    float rimStrength,
    float viewDepth,
    bool doReceiveShadows,
    sampler2DArray dirShadowMap,
    samplerCubeArray ptShadowMap,
    sampler2DArray spShadowMap,
    int lightSteps,
    float extraDirShadow)
{
    float feather = max(smoothness, 0.001);
    float specExp = mix(128.0, 8.0, clamp(roughness, 0.04, 1.0));
    vec3 Lo = vec3(0.0);
    vec3 totalLight = vec3(0.0);

    if (hasDirectionalLight == 1)
    {
        vec3 L = normalize(-directionalLight.direction.xyz);
        float NdotL = dot(N, L);
        float ramp = ToonLightRamp(NdotL, threshold, feather, lightSteps);

        bool castShadows = directionalLight.direction.w > 0.5;
        float shadow = (castShadows && doReceiveShadows)
            ? calculateDirectionalShadow(
                dirShadowMap, worldPos, N, L, viewDepth,
                directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius)
            : 0.0;
        shadow = max(shadow, extraDirShadow);
        ramp *= (1.0 - shadow);

        vec3 radiance = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.w * INV_PI;
        vec3 diffuse = mix(albedo * shadeColor, albedo, ramp);

        vec3 H = normalize(V + L);
        float spec = pow(max(dot(N, H), 0.0), specExp);
        float specBand = smoothstep(0.45, 0.55, spec) * specStrength * (1.0 - shadow) * step(0.0, NdotL);

        Lo += (diffuse + vec3(specBand)) * radiance;
        totalLight += radiance * (1.0 - shadow);
    }

    int numPoints = min(pointLightCount, MAX_POINT_LIGHTS);
    for (int i = 0; i < numPoints; ++i)
    {
        PointLight light = pointLights[i];
        vec3 toLight = light.position.xyz - worldPos;
        float dist2 = dot(toLight, toLight);
        if (dist2 > light.radius * light.radius)
            continue;

        vec3 L = toLight * inversesqrt(max(dist2, 1e-8));
        float NdotL = dot(N, L);
        float ramp = ToonLightRamp(NdotL, threshold, feather, lightSteps);
        float attenuation = ComputeWindowedAttenuation(dist2, light.radius);

        float shadow = (light.shadowIndex >= 0 && doReceiveShadows)
            ? calculatePointLightShadow(
                ptShadowMap, light.shadowIndex, worldPos,
                light.position.xyz, light.radius, N,
                light.shadowBias, light.blurRadius)
            : 0.0;
        ramp *= (1.0 - shadow);

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.w * attenuation * INV_PI;
        vec3 diffuse = mix(albedo * shadeColor, albedo, ramp);

        vec3 H = normalize(V + L);
        float spec = pow(max(dot(N, H), 0.0), specExp);
        float specBand = smoothstep(0.45, 0.55, spec) * specStrength * (1.0 - shadow) * step(0.0, NdotL);

        Lo += (diffuse + vec3(specBand)) * radiance;
        totalLight += radiance * (1.0 - shadow);
    }

    int numSpots = min(spotLightCount, MAX_SPOT_LIGHTS);
    for (int i = 0; i < numSpots; ++i)
    {
        SpotLight light = spotLights[i];
        vec3 toLight = light.position.xyz - worldPos;
        float dist2 = dot(toLight, toLight);
        float radius = light.position.w;
        if (dist2 > radius * radius)
            continue;

        vec3 L = toLight * inversesqrt(max(dist2, 1e-8));
        float theta = dot(L, normalize(-light.direction.xyz));
        float innerCutoff = light.cutoffs.x;
        float outerCutoff = light.cutoffs.y;
        if (theta < outerCutoff)
            continue;

        float spotFactor = clamp((theta - outerCutoff) / max(0.0001, innerCutoff - outerCutoff), 0.0, 1.0);
        float attenuation = ComputeWindowedAttenuation(dist2, radius) * spotFactor;

        float NdotL = dot(N, L);
        float ramp = ToonLightRamp(NdotL, threshold, feather, lightSteps);

        int sIndex = int(light.direction.w);
        float shadow = (sIndex >= 0 && doReceiveShadows)
            ? calculateSpotLightShadow(
                spShadowMap, sIndex, worldPos,
                light.lightSpaceMatrix, N,
                light.cutoffs.z, light.cutoffs.w)
            : 0.0;
        ramp *= (1.0 - shadow);

        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.w * attenuation * INV_PI;
        vec3 diffuse = mix(albedo * shadeColor, albedo, ramp);

        vec3 H = normalize(V + L);
        float spec = pow(max(dot(N, H), 0.0), specExp);
        float specBand = smoothstep(0.45, 0.55, spec) * specStrength * (1.0 - shadow) * step(0.0, NdotL);

        Lo += (diffuse + vec3(specBand)) * radiance;
        totalLight += radiance * (1.0 - shadow);
    }

    if (rimStrength > 0.0001)
    {
        float rimDot = 1.0 - max(dot(N, V), 0.0);
        float rimBand = smoothstep(0.55, 0.75, pow(rimDot, 3.0)) * rimStrength;
        Lo += rimColor * rimBand * max(totalLight, vec3(0.25));
    }

    return Lo;
}

vec3 EvaluateDirectToonLighting(
    vec3 worldPos,
    vec3 N,
    vec3 V,
    vec3 albedo,
    float roughness,
    vec3 shadeColor,
    float threshold,
    float smoothness,
    float specStrength,
    vec3 rimColor,
    float rimStrength,
    float viewDepth,
    bool doReceiveShadows,
    sampler2DArray dirShadowMap,
    samplerCubeArray ptShadowMap,
    sampler2DArray spShadowMap)
{
    return EvaluateDirectToonLighting(worldPos, N, V, albedo, roughness, shadeColor,
        threshold, smoothness, specStrength, rimColor, rimStrength, viewDepth,
        doReceiveShadows, dirShadowMap, ptShadowMap, spShadowMap, 2, 0.0);
}

#endif
