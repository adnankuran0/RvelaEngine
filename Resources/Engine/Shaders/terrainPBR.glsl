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
#include "Common/Lighting.glsl"
#include "Common/TerrainSurface.glsl"
#include "Common/TerrainBrush.glsl"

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

#ifdef RV_TERRAIN_TOON
#include "Common/TerrainToon.glsl"
uniform vec4 u_ToonShade;
uniform vec4 u_ToonControls;
#endif

void main()
{
#ifndef NO_TERRAIN_HOLES
    if (IsTerrainHole(v_TerrainUV))
        discard;
#endif

    vec3 geomN, geomT, geomB;
    ComputeTerrainGeometryFrame(v_TerrainUV, geomN, geomT, geomB);

    float distToCam = distance(camPos, v_WorldPos);
    TerrainSurfaceSample surf = EvaluateTerrainLayers(v_TerrainUV, v_WorldPos, geomN, geomT, geomB, distToCam, u_UseTerrainGBuffer);

    vec2 screenUV = gl_FragCoord.xy / windowSize;
    vec3 albedo = surf.albedo;
    vec3 Nmap = surf.worldNormal;
    float roughness = surf.roughness;
    float metallic = surf.metallic;
    if (u_UseTerrainGBuffer)
    {
        vec3 viewN = texture(u_EngineNormalTexture, screenUV).rgb;
        Nmap = normalize(mat3(invView) * viewN);
        roughness = clamp(texture(u_GBufferRoughness, screenUV).r, 0.04, 1.0);
        metallic = texture(u_GBufferMetallic, screenUV).r;
    }

    float screenAO = useSSAO ? texture(ssaoTexture, screenUV).r : 1.0;
    float ao = surf.ao * screenAO;

    vec3 V = normalize(camPos - v_WorldPos);
    float viewDepth = abs(view[0][2] * v_WorldPos.x + view[1][2] * v_WorldPos.y + view[2][2] * v_WorldPos.z + view[3][2]);
    float extraDirShadow = (useContactShadows && receiveShadows) ? texture(contactShadowTexture, screenUV).r : 0.0;

#ifdef RV_TERRAIN_TOON
    vec3 lit = ShadeToonTerrain(v_WorldPos, Nmap, V, albedo, roughness, ao, viewDepth,
        receiveShadows, extraDirShadow, u_ToonShade, u_ToonControls);
#else
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 Lo = EvaluateDirectPBRLighting(
        v_WorldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
        viewDepth, receiveShadows, extraDirShadow,
        shadowMap, pointShadowMap, spotShadowMap
    );

    vec3 ambient = EvaluateAmbientIBL(
        v_WorldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
        ao, useIBL, iblIntensity, ambientColor, ambientIntensity,
        irradianceMap, prefilterMap, brdfLUT
    );

    vec3 lit = ambient + Lo;
#endif
    vec3 finalColor = ApplyTerrainBrushOverlay(lit, v_WorldPos, u_ShowBrushRing, u_BrushWorldPos, u_BrushRadius, u_BrushFalloff, u_BrushColor);
    FragColor = vec4(finalColor, 1.0);
}
