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

out vec4 FragColor;

in vec2 TexCoords;

#include "Common/Camera.glsl"
#include "Common/Depth.glsl"
#include "Common/Lighting.glsl"
#include "Common/TerrainBrush.glsl"

layout(binding = 0) uniform sampler2D u_GBufferAlbedoAO;
layout(binding = 1) uniform sampler2D u_GBufferNormal;
layout(binding = 2) uniform sampler2D u_GBufferRoughness;
layout(binding = 3) uniform sampler2D u_GBufferMetallic;
layout(binding = 4) uniform sampler2D u_GBufferDepth;
layout(binding = 5) uniform usampler2D u_GBufferEntity;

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

uniform bool u_ShowBrushRing = false;
uniform uint u_BrushEntityID;
uniform vec3 u_BrushWorldPos = vec3(0.0);
uniform float u_BrushRadius = 0.0;
uniform float u_BrushFalloff = 0.0;
uniform vec4 u_BrushColor = vec4(1.0);

#ifdef RV_TERRAIN_TOON
#include "Common/TerrainToon.glsl"
const int MaxToonTerrains = 32;
uniform uint u_ToonEntities[MaxToonTerrains];
uniform vec4 u_ToonShade[MaxToonTerrains];
uniform vec4 u_ToonControls[MaxToonTerrains];
uniform int u_ToonCount;

int TerrainStyleIndex()
{
    if (u_ToonCount == 0)
        return 0;
    uint id = texture(u_GBufferEntity, TexCoords).r;
    int lo = 0, hi = u_ToonCount;
    while (lo < hi)
    {
        int mid = (lo + hi) / 2;
        uint key = u_ToonEntities[mid];
        if (key == id) return mid;
        if (key < id) lo = mid + 1;
        else hi = mid;
    }
    return -1;
}
#endif

void main()
{
    vec4 albedoAO = texture(u_GBufferAlbedoAO, TexCoords);
    if (albedoAO.a <= 0.01)
        discard;

    float depth = texture(u_GBufferDepth, TexCoords).r;
    if (depth >= 1.0)
        discard;

    vec3 viewPos = ReconstructViewPos(TexCoords, depth, invProjection);
    vec3 worldPos = (invView * vec4(viewPos, 1.0)).xyz;

    bool receiveShadows = (albedoAO.a >= 0.48);
    float terrainAO = receiveShadows
        ? clamp((albedoAO.a - 0.5) * 2.0, 0.0, 1.0)
        : clamp((albedoAO.a - 0.05) / 0.4, 0.0, 1.0);

    vec3 albedo = albedoAO.rgb;
    vec3 viewN = texture(u_GBufferNormal, TexCoords).rgb;
    vec3 Nmap = normalize(mat3(invView) * viewN);
    float roughness = clamp(texture(u_GBufferRoughness, TexCoords).r, 0.04, 1.0);
    float metallic = texture(u_GBufferMetallic, TexCoords).r;
    float ssao = useSSAO ? texture(ssaoTexture, TexCoords).r : 1.0;
    float ao = terrainAO * ssao;

    vec3 V = normalize(camPos - worldPos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float extraDirShadow = (useContactShadows && receiveShadows) ? texture(contactShadowTexture, TexCoords).r : 0.0;

    vec3 lit;
#ifdef RV_TERRAIN_TOON
    int style = TerrainStyleIndex();
    if (style >= 0)
    {
        lit = ShadeToonTerrain(worldPos, Nmap, V, albedo, roughness, ao, abs(viewPos.z),
            receiveShadows, extraDirShadow, u_ToonShade[style], u_ToonControls[style]);
    }
    else
#endif
    {
        vec3 Lo = EvaluateDirectPBRLighting(
            worldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
            abs(viewPos.z), receiveShadows, extraDirShadow,
            shadowMap, pointShadowMap, spotShadowMap
        );

        vec3 ambient = EvaluateAmbientIBL(
            worldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
            ao, useIBL, iblIntensity, ambientColor, ambientIntensity,
            irradianceMap, prefilterMap, brdfLUT
        );
        lit = ambient + Lo;
    }

    bool showBrush = u_ShowBrushRing && texture(u_GBufferEntity, TexCoords).r == u_BrushEntityID;
    vec3 finalColor = ApplyTerrainBrushOverlay(lit, worldPos, showBrush, u_BrushWorldPos, u_BrushRadius, u_BrushFalloff, u_BrushColor);
    FragColor = vec4(finalColor, 1.0);
}
