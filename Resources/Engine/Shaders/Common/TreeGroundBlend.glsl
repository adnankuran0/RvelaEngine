#define RV_TREE_GROUND_BLEND
#include "TerrainSurface.glsl"

uniform mat4 u_WorldToTerrain;
flat in vec3 v_GroundBlend;

void BlendTreeGround(vec3 worldPos, inout vec3 color, inout vec3 normal,
                     inout float rough, inout float metal, inout float ao)
{
    if (v_GroundBlend.x <= 0.0)
        return;

    vec3 local = (u_WorldToTerrain * vec4(worldPos, 1.0)).xyz;
    vec2 uv = local.xz / u_TerrainDims.xz + 0.5;
    vec2 uvDx = dFdx(uv), uvDy = dFdy(uv);
    vec3 dx = dFdx(worldPos), dy = dFdy(worldPos);
    if (local.y >= v_GroundBlend.z + v_GroundBlend.y ||
        any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1))))
        return;

    float height = SampleTerrainNormalizedHeight(uv);
    float gap = local.y - height * u_TerrainDims.y;
    if (gap >= v_GroundBlend.y)
        return;

    vec3 ground = (u_Model * vec4(TerrainUVToLocalPos(uv, height), 1.0)).xyz;
    vec3 n, t, b;
    ComputeTerrainGeometryFrame(uv, n, t, b);
    vec3 up = u_Model[1].xyz;
    vec3 projectionAxis = up / max(dot(n, up), 1e-5);
    dx -= projectionAxis * dot(n, dx);
    dy -= projectionAxis * dot(n, dy);
#ifdef RV_PROP_ALBEDO
    const bool skipSurfaceMaps = true;
#else
    const bool skipSurfaceMaps = false;
#endif
    TerrainSurfaceSample soil = EvaluateTerrainLayersGrad(uv, ground, n, t, b,
        distance(camPos, ground), skipSurfaceMaps, dx, dy, uvDx, uvDy);
    float w = v_GroundBlend.x * (1.0 - smoothstep(0.0, v_GroundBlend.y, gap));
    color = mix(color, soil.albedo, w);
#ifndef RV_PROP_ALBEDO
    vec3 blended = mix(normal, soil.worldNormal, w);
    if (dot(blended, blended) > 1e-6)
        normal = normalize(blended);
    rough = mix(rough, soil.roughness, w);
    metal = mix(metal, soil.metallic, w);
    ao = mix(ao, soil.ao, w);
#endif
}
