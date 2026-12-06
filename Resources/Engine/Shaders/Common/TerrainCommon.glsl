#ifndef RV_TERRAIN_COMMON_GLSL
#define RV_TERRAIN_COMMON_GLSL

layout(binding = 0) uniform sampler2DArray u_AlbedoHeightArray;
layout(binding = 1) uniform sampler2DArray u_NormalArray;
layout(binding = 2) uniform sampler2DArray u_ARMArray;
layout(binding = 3) uniform sampler2D u_HeightMap;
layout(binding = 4) uniform sampler2D u_HoleMap;
layout(binding = 5) uniform sampler2D u_SplatMap0;
layout(binding = 18) uniform sampler2D u_SplatMap1;

uniform mat4 u_Model;
uniform mat3 u_NormalMatrix;
uniform vec3 u_TerrainDims;      // x = worldWidth, y = maxHeight, z = worldLength
uniform vec2 u_HeightMapTexel;   // x = float(heightRes), y = float(heightRes - 1)
uniform float u_PatchGridQuads;  // e.g. 32.0
uniform vec3 u_MorphCamPos;

uniform float u_AntiTilingStrength;
uniform float u_TriplanarSlopeThreshold;

uniform vec4 u_LayerTint[8];
uniform vec4 u_LayerTile[8];      // xy = 1.0 / tileSize, zw = tileOffset
uniform vec4 u_LayerPBR[8];       // x = roughness, y = metallic, z = ao, w = normalScale
uniform vec4 u_LayerBlend[8];     // x = heightBlendStrength, y = useTriplanar, z = triplanarSharpness, w = enabled
uniform vec4 u_LayerAutoSlope[8]; // x = autoBySlope, y = minSlopeDeg, z = maxSlopeDeg, w = slopeBlendDeg
uniform vec4 u_LayerTexFlags[8];  // x = hasAlbedo, y = hasNormal, z = hasARMOrRoughMetal, w = hasHeight

float SampleTerrainNormalizedHeight(vec2 terrainUV)
{
    vec2 clampedUV = clamp(terrainUV, 0.0, 1.0);
    vec2 texUV = (clampedUV * u_HeightMapTexel.y + 0.5) / u_HeightMapTexel.x;
    return textureLod(u_HeightMap, texUV, 0.0).r;
}

vec3 TerrainUVToLocalPos(vec2 terrainUV, float normalizedHeight)
{
    return vec3(
        (terrainUV.x - 0.5) * u_TerrainDims.x,
        normalizedHeight * u_TerrainDims.y,
        (terrainUV.y - 0.5) * u_TerrainDims.z
    );
}

struct TerrainVertexOutput
{
    vec4 worldPos;
    vec3 localPos;
    vec2 terrainUV;
};

TerrainVertexOutput EvaluateCDLODVertex(vec3 gridPosSkirt, vec4 nodeOffsetScale, vec2 nodeMorph)
{
    vec2 gridPos = gridPosSkirt.xy;
    float skirtFlag = gridPosSkirt.z;

    vec2 baseUV = clamp(nodeOffsetScale.xy + (gridPos / u_PatchGridQuads) * nodeOffsetScale.z, 0.0, 1.0);
    float baseH = SampleTerrainNormalizedHeight(baseUV);
    vec3 baseWorld = (u_Model * vec4(TerrainUVToLocalPos(baseUV, baseH), 1.0)).xyz;

    float dist = distance(u_MorphCamPos, baseWorld);
    float morphK = clamp((dist - nodeMorph.x) * nodeMorph.y, 0.0, 1.0);

    vec2 oddFrac = fract(gridPos * 0.5) * 2.0;
    vec2 morphedGrid = gridPos - oddFrac * morphK;

    TerrainVertexOutput res;
    res.terrainUV = clamp(nodeOffsetScale.xy + (morphedGrid / u_PatchGridQuads) * nodeOffsetScale.z, 0.0, 1.0);
    float finalH = SampleTerrainNormalizedHeight(res.terrainUV);
    res.localPos = TerrainUVToLocalPos(res.terrainUV, finalH);
    if (skirtFlag > 0.5)
    {
        float skirtDrop = max(1.5, nodeOffsetScale.z * max(u_TerrainDims.x, u_TerrainDims.z) * 0.05);
        res.localPos.y -= skirtDrop;
    }
    res.worldPos = u_Model * vec4(res.localPos, 1.0);
    return res;
}

bool IsTerrainHole(vec2 terrainUV)
{
    float quads = max(1.0, u_HeightMapTexel.y);
    vec2 holeUV = clamp(terrainUV, vec2(0.5 / quads), vec2((quads - 0.5) / quads));
    return textureLod(u_HoleMap, holeUV, 0.0).r > 0.5;
}

void ComputeTerrainGeometryFrame(vec2 terrainUV, out vec3 outWorldNormal, out vec3 outWorldTangent, out vec3 outWorldBitangent)
{
    float stepUV = 1.0 / max(1.0, u_HeightMapTexel.y);
    float hL = SampleTerrainNormalizedHeight(terrainUV - vec2(stepUV, 0.0)) * u_TerrainDims.y;
    float hR = SampleTerrainNormalizedHeight(terrainUV + vec2(stepUV, 0.0)) * u_TerrainDims.y;
    float hD = SampleTerrainNormalizedHeight(terrainUV - vec2(0.0, stepUV)) * u_TerrainDims.y;
    float hU = SampleTerrainNormalizedHeight(terrainUV + vec2(0.0, stepUV)) * u_TerrainDims.y;

    float dx = (2.0 * stepUV) * u_TerrainDims.x;
    float dz = (2.0 * stepUV) * u_TerrainDims.z;

    vec3 localN = normalize(vec3((hL - hR) / max(0.0001, dx), 1.0, (hD - hU) / max(0.0001, dz)));
    vec3 localT = normalize(vec3(1.0, (hR - hL) / max(0.0001, dx), 0.0));

    outWorldNormal = normalize(u_NormalMatrix * localN);
    outWorldTangent = normalize(mat3(u_Model) * localT);
    outWorldTangent = normalize(outWorldTangent - dot(outWorldTangent, outWorldNormal) * outWorldNormal);
    outWorldBitangent = normalize(cross(outWorldNormal, outWorldTangent));
}

#endif
