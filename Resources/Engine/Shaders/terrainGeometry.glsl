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
#ifdef NO_TERRAIN_HOLES
layout(early_fragment_tests) in;
#endif

#include "Common/Camera.glsl"
#include "Common/TerrainSurface.glsl"

in vec3 v_WorldPos;
in vec2 v_TerrainUV;

#ifdef RV_OVERDRAW
layout(location = 0) out vec4 o_Overdraw;
#else
layout(location = 0) out vec3 gNormal;
layout(location = 1) out float gRoughness;
layout(location = 2) out float gMetallic;
layout(location = 3) out uint gEntityID;
layout(location = 4) out vec4 gAlbedoAO;
#endif

uniform uint u_EntityID;
uniform bool u_ReceiveShadows = true;

void main()
{
#ifndef NO_TERRAIN_HOLES
    if (IsTerrainHole(v_TerrainUV))
        discard;
#endif

#ifdef RV_OVERDRAW
    o_Overdraw = vec4(1.0, 0.0, 0.0, 0.0);
#else
    vec3 geomN, geomT, geomB;
    ComputeTerrainGeometryFrame(v_TerrainUV, geomN, geomT, geomB);

    float distToCam = distance(camPos, v_WorldPos);
    TerrainSurfaceSample surf = EvaluateTerrainLayers(v_TerrainUV, v_WorldPos, geomN, geomT, geomB, distToCam);

    gNormal = normalize(mat3(view) * surf.worldNormal);
    gRoughness = surf.roughness;
    gMetallic = surf.metallic;
    gEntityID = u_EntityID;

    float encodedAO = clamp(surf.ao, 0.0, 1.0);
    float packedAlpha = u_ReceiveShadows ? (0.5 + 0.5 * encodedAO) : (0.05 + 0.4 * encodedAO);
    gAlbedoAO = vec4(surf.albedo, packedAlpha);
#endif
}
