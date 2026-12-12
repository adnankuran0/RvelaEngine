#ifndef REFLECTION_PROBE_GLSL
#define REFLECTION_PROBE_GLSL

layout(binding = 28) uniform samplerCubeArray reflectionProbeArray;

struct ReflectionProbeData {
    vec4 position;     // xyz: center, w: intensity
    vec4 boxExtents;   // xyz: extents, w: blendDistance
    vec4 originOffset; // xyz: originOffset, w: priority
    vec4 params;       // x: boxProjection, y: interior, z: cubeIndex
};

#define MAX_REFLECTION_PROBES 8

layout(std140, binding = 2) uniform ReflectionProbeUBO {
    ReflectionProbeData u_ReflectionProbes[MAX_REFLECTION_PROBES];
    int u_ReflectionProbeCount;
    int _rpPad0;
    int _rpPad1;
    int _rpPad2;
};

vec3 EvaluateReflectionProbes(vec3 worldPos, vec3 N, vec3 V, float roughness, vec3 skyboxPrefiltered)
{
    int probeCount = min(u_ReflectionProbeCount, MAX_REFLECTION_PROBES);
    if (probeCount <= 0)
        return skyboxPrefiltered;

    vec3 R = reflect(-V, N);
    float lod = roughness * 7.0;

    vec3 accumColor = vec3(0.0);
    float accumWeighted = 0.0;
    float accumCoverage = 0.0;
    float maxInterior = 0.0;

    for (int i = 0; i < probeCount; ++i)
    {
        float cubeIdx = u_ReflectionProbes[i].params.z;
        if (cubeIdx < 0.0) continue;

        vec3 pCenter = u_ReflectionProbes[i].position.xyz;
        float intensity = u_ReflectionProbes[i].position.w;
        vec3 boxExtents = u_ReflectionProbes[i].boxExtents.xyz;
        float blendDist = u_ReflectionProbes[i].boxExtents.w;
        vec3 originOffset = u_ReflectionProbes[i].originOffset.xyz;
        float priority = u_ReflectionProbes[i].originOffset.w;
        bool boxProj = (u_ReflectionProbes[i].params.x > 0.5);
        bool interior = (u_ReflectionProbes[i].params.y > 0.5);

        vec3 localPos = worldPos - pCenter;
        vec3 absLocal = abs(localPos);
        if (absLocal.x > boxExtents.x || absLocal.y > boxExtents.y || absLocal.z > boxExtents.z)
            continue;

        float baseWeight = 1.0;
        if (blendDist > 0.001)
        {
            vec3 axisBlendDist = min(vec3(blendDist), max(boxExtents, vec3(0.0001)));
            vec3 blendAxes = clamp((boxExtents - absLocal) / axisBlendDist, 0.0, 1.0);
            baseWeight = blendAxes.x * blendAxes.y * blendAxes.z;
        }

        if (baseWeight <= 0.0001) continue;

        float priorityWeight = baseWeight * (1.0 + max(priority, 0.0) * 4.0);

        vec3 sampleDir = R;
        if (boxProj)
        {
            vec3 safeDir = mix(R, vec3(0.00001), lessThan(abs(R), vec3(0.00001)));
            vec3 clampedLocalPos = clamp(localPos, -boxExtents * 0.999, boxExtents * 0.999);

            vec3 rbmax = (boxExtents - clampedLocalPos) / safeDir;
            vec3 rbmin = (-boxExtents - clampedLocalPos) / safeDir;
            vec3 rbminmax = mix(rbmin, rbmax, greaterThan(safeDir, vec3(0.0)));
            float fa = min(min(rbminmax.x, rbminmax.y), rbminmax.z);

            sampleDir = (clampedLocalPos + safeDir * fa) - originOffset;
        }

        vec3 probeColor = textureLod(reflectionProbeArray, vec4(sampleDir, cubeIdx), lod).rgb * intensity;

        accumColor += probeColor * priorityWeight;
        accumWeighted += priorityWeight;
        accumCoverage = min(1.0, accumCoverage + baseWeight);

        if (interior)
            maxInterior = max(maxInterior, baseWeight);
    }

    if (accumWeighted > 0.0001)
    {
        vec3 probeSpecular = accumColor / accumWeighted;
        vec3 skyContrib = skyboxPrefiltered * (1.0 - maxInterior);
        return mix(skyContrib, probeSpecular, accumCoverage);
    }

    return skyboxPrefiltered;
}

#endif
