uniform bool u_SurfaceReady;
layout(binding = 21) uniform sampler2D u_SurfaceColorAO;
layout(binding = 22) uniform sampler2D u_SurfaceNormalRM;

TerrainSurfaceSample SampleTerrainSurface(vec2 uv, vec3 pos, bool skipNormalAndARM)
{
    float distToCam = distance(camPos, pos);
    float blend = u_SurfaceReady ? smoothstep(55.0, 85.0, distToCam) : 0.0;
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    vec3 px = dFdx(pos), py = dFdy(pos);
    TerrainSurfaceSample surf;
    if (blend < 1.0)
    {
        vec3 geomN, geomT, geomB;
        ComputeTerrainGeometryFrame(uv, geomN, geomT, geomB);
        surf = EvaluateTerrainLayersGrad(uv, pos, geomN, geomT, geomB,
            distToCam, skipNormalAndARM, px, py, dx, dy);
    }
    if (blend > 0.0)
    {
        vec4 color = textureGrad(u_SurfaceColorAO, uv, dx, dy);
        vec4 rm = textureGrad(u_SurfaceNormalRM, uv, dx, dy);
        vec2 e = rm.xy * 2.0 - 1.0;
        vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
        n.xy -= sign(n.xy) * max(-n.z, 0.0);
        TerrainSurfaceSample farSurf = TerrainSurfaceSample(color.rgb, normalize(n.xzy), rm.z, rm.w, color.a);
        if (blend >= 1.0)
            surf = farSurf;
        else
        {
            surf.albedo = mix(surf.albedo, farSurf.albedo, blend);
            surf.worldNormal = normalize(mix(surf.worldNormal, farSurf.worldNormal, blend));
            surf.roughness = mix(surf.roughness, farSurf.roughness, blend);
            surf.metallic = mix(surf.metallic, farSurf.metallic, blend);
            surf.ao = mix(surf.ao, farSurf.ao, blend);
        }
    }
    return surf;
}
