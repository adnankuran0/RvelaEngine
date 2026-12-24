#shader compute
#version 460 core
#define RV_SURFACE_BAKE
#include "Common/TerrainSurface.glsl"

layout(local_size_x = 8, local_size_y = 8) in;
layout(rgba8, binding = 0) writeonly uniform image2D outColorAO;
layout(rgba8, binding = 1) writeonly uniform image2D outNormalRM;
uniform int u_Row;

vec3 terrainPoint(vec2 uv)
{
    vec3 p = TerrainUVToLocalPos(uv, SampleTerrainNormalizedHeight(uv));
    return (u_Model * vec4(p, 1.0)).xyz;
}

void main()
{
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, u_Row);
    vec2 stepUV = 1.0 / vec2(imageSize(outColorAO));
    vec2 uv = (vec2(pixel) + 0.5) * stepUV;
    vec3 n, t, b;
    ComputeTerrainGeometryFrame(uv, n, t, b);
    vec3 p = terrainPoint(uv);
    vec2 dx = vec2(stepUV.x, 0.0);
    vec2 dy = vec2(0.0, stepUV.y);
    // At 85 units anti-tiling reaches its full strength.
    TerrainSurfaceSample s = EvaluateTerrainLayersGrad(uv, p, n, t, b, 85.0, false,
        terrainPoint(uv + dx) - p, terrainPoint(uv + dy) - p, dx, dy);
    // Y-up octahedral normal, leaving two channels for roughness and metalness.
    vec3 v = s.worldNormal.xzy;
    v /= dot(abs(v), vec3(1.0));
    vec2 enc = v.xy;
    if (v.z < 0.0)
        enc = (1.0 - abs(enc.yx)) * mix(vec2(-1.0), vec2(1.0), greaterThanEqual(enc, vec2(0.0)));
    imageStore(outColorAO, pixel, vec4(s.albedo, s.ao));
    imageStore(outNormalRM, pixel, vec4(enc * 0.5 + 0.5, s.roughness, s.metallic));
}
