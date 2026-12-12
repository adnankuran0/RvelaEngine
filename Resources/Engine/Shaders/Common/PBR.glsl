#ifndef PBR_GLSL
#define PBR_GLSL

#include "Constants.glsl"

float Pow5(float x)
{
    float x2 = x * x;
    return x2 * x2 * x;
}

float DistributionGGX(vec3 N, vec3 H, float roughness)
{
    float r = max(roughness, 0.04);
    float a = r * r;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = NdotH2 * (a2 - 1.0) + 1.0;
    denom = PI * denom * denom;
    return a2 / max(denom, 1e-6);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    return NdotV / (NdotV * (1.0 - k) + k);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * Pow5(clamp(1.0 - cosTheta, 0.0, 1.0));
}

vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * Pow5(clamp(1.0 - cosTheta, 0.0, 1.0));
}

vec3 EvaluateCookTorranceBRDF(
    vec3 N,
    vec3 V,
    vec3 L,
    float NdotV,
    float NdotL,
    float G_V,
    vec3 albedoOverPI,
    vec3 F0,
    float roughness,
    float metallic,
    float specScale)
{
    vec3 H = normalize(V + L);
    float NDF = DistributionGGX(N, H, roughness);
    float G = G_V * GeometrySchlickGGX(NdotL, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 specular = ((NDF * G * F) / (4.0 * NdotV * NdotL + 0.0001)) * specScale;
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * albedoOverPI + specular) * NdotL;
}

float ComputeWindowedAttenuation(float dist2, float radius)
{
    float radius2 = max(radius * radius, 0.0001);
    float factor = dist2 / radius2;
    float num = clamp(1.0 - factor * factor, 0.0, 1.0);
    return (num * num) / (dist2 + 1.0);
}

#endif