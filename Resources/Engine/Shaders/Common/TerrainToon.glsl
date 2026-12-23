#ifndef RV_TERRAIN_TOON_GLSL
#define RV_TERRAIN_TOON_GLSL

vec3 ShadeToonTerrain(vec3 worldPos, vec3 N, vec3 V, vec3 albedo, float roughness,
                      float ao, float viewDepth, bool shadows, float contact,
                      vec4 shade, vec4 controls)
{
    vec3 direct = EvaluateDirectToonLighting(
        worldPos, N, V, albedo, roughness, shade.rgb, shade.a, controls.x, controls.w,
        vec3(0.0), 0.0, viewDepth, shadows, shadowMap, pointShadowMap, spotShadowMap,
        int(controls.y), contact);
    vec3 gi = useIBL
        ? textureLod(irradianceMap, N, 0.0).rgb * (iblIntensity * 0.35)
        : ambientColor * ambientIntensity;
    return direct + gi * mix(albedo * shade.rgb, albedo, 0.5) * (ao * controls.z);
}

#endif
