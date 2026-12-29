#shader compute
#version 460 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#include "Common/Camera.glsl"
#include "Common/Constants.glsl"
#include "Common/Lights.glsl"

layout(rgba16f, binding = 0) writeonly uniform image3D u_CurrScattering;

layout(binding = 0) uniform sampler3D u_PrevScattering;
layout(binding = 1) uniform sampler2DArray u_DirectionalShadowMap;
layout(binding = 2) uniform samplerCubeArray u_PointShadowMap;
layout(binding = 3) uniform sampler2DArray u_SpotShadowMap;

uniform ivec3 u_GridSize;
uniform float u_FogNear;
uniform float u_FogFar;
uniform float u_FogDensity;
uniform float u_Extinction;
uniform float u_Anisotropy;
uniform float u_HeightFalloff;
uniform float u_BaseHeight;
uniform float u_AmbientIntensity;
uniform vec3 u_FogColor;

uniform mat4 u_PrevView;
uniform mat4 u_PrevViewProj;
uniform bool u_HistoryValid;
uniform float u_TemporalBlend;
uniform uint u_FrameIndex;

float SliceToDepth(float sliceNorm)
{
    return u_FogNear * pow(u_FogFar / u_FogNear, sliceNorm);
}

float DepthToSlice(float depth)
{
    return log(max(depth, u_FogNear) / u_FogNear) / log(u_FogFar / u_FogNear);
}

uint Hash3D(uvec3 v)
{
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v.x ^ v.y ^ v.z;
}

float FroxelNoise3D(ivec3 id, uint frameIdx)
{
    float spatial = float(Hash3D(uvec3(id)) & 0x00FFFFFFu) / 16777216.0;
    return fract(spatial + float(frameIdx % 64u) * 0.61803398875);
}

float HenyeyGreenstein(float cosTheta, float g)
{
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * cosTheta, 0.0001);
    return (1.0 - g2) / (4.0 * PI * denom * sqrt(denom));
}

float ComputeWindowedAttenuation(float dist2, float radius)
{
    float radius2 = max(radius * radius, 0.0001);
    float factor = dist2 / radius2;
    float num = clamp(1.0 - factor * factor, 0.0, 1.0);
    return (num * num) / (dist2 + 1.0);
}

float GetFogDensity(vec3 pos)
{
    float height = pos.y - u_BaseHeight;
    return u_FogDensity * exp(-max(height, 0.0) * u_HeightFalloff);
}

float SampleDirectionalShadowFast(vec3 worldPos, float viewDepth, float rotAngle)
{
    int numCascades = clamp(directionalLight.cascadeCount, 1, NUM_CASCADES);
    int cascadeIndex = numCascades - 1;
    for (int i = 0; i < numCascades - 1; ++i)
    {
        if (viewDepth < cascadeSplits[i])
        {
            cascadeIndex = i;
            break;
        }
    }

    vec4 fragPosLightSpace = cascadeMatrices[cascadeIndex] * vec4(worldPos, 1.0);
    vec3 projCoords = (fragPosLightSpace.xyz / fragPosLightSpace.w) * 0.5 + 0.5;
    if (projCoords.z < 0.0 || projCoords.z > 1.0 || any(lessThan(projCoords.xy, vec2(0.0))) || any(greaterThan(projCoords.xy, vec2(1.0))))
        return 0.0;

    float bias = max(directionalLight.shadowBias, 0.001) * (1.0 + float(cascadeIndex) * 0.5);
    vec2 texelSize = 1.0 / vec2(textureSize(u_DirectionalShadowMap, 0).xy);
    float c = cos(rotAngle);
    float s = sin(rotAngle);
    mat2 rot = mat2(c, -s, s, c);
    const vec2 offsets[4] = vec2[4](
        vec2(-0.75, -0.25),
        vec2( 0.25, -0.75),
        vec2( 0.75,  0.25),
        vec2(-0.25,  0.75)
    );
    float shadow = 0.0;
    for (int tap = 0; tap < 4; ++tap)
    {
        vec2 uvTap = projCoords.xy + (rot * offsets[tap]) * texelSize * 1.35;
        float closestDepth = texture(u_DirectionalShadowMap, vec3(uvTap, float(cascadeIndex))).r;
        shadow += (projCoords.z - bias > closestDepth) ? 0.25 : 0.0;
    }

    float maxDist = cascadeSplits[numCascades - 1];
    float fadeStart = maxDist * 0.85;
    if (viewDepth > fadeStart)
    {
        float fade = clamp((maxDist - viewDepth) / max(0.0001, (maxDist - fadeStart)), 0.0, 1.0);
        shadow *= fade;
    }

    return shadow;
}

float SamplePointShadowFast(int shadowIndex, vec3 worldPos, vec3 lightPos, float radius, float shadowBias)
{
    vec3 fragToLight = worldPos - lightPos;
    float currentDepth = length(fragToLight);
    if (currentDepth <= 0.0001 || currentDepth >= radius)
        return 0.0;

    float bias = max(shadowBias, 0.002);
    float shadowDepth = (currentDepth - bias) / max(radius, 0.001);
    float closestDepth = texture(u_PointShadowMap, vec4(fragToLight, float(shadowIndex))).r;
    return (shadowDepth > closestDepth) ? 1.0 : 0.0;
}

float SampleSpotShadowFast(int shadowIndex, vec3 worldPos, mat4 lightSpaceMatrix, float shadowBias)
{
    vec4 fragPosLightSpace = lightSpaceMatrix * vec4(worldPos, 1.0);
    if (fragPosLightSpace.w <= 0.0)
        return 0.0;

    vec3 projCoords = (fragPosLightSpace.xyz / fragPosLightSpace.w) * 0.5 + 0.5;
    if (projCoords.z < 0.0 || projCoords.z > 1.0 || any(lessThan(projCoords.xy, vec2(0.0))) || any(greaterThan(projCoords.xy, vec2(1.0))))
        return 0.0;

    float bias = max(shadowBias, 0.001);
    float closestDepth = texture(u_SpotShadowMap, vec3(projCoords.xy, float(shadowIndex))).r;
    return (projCoords.z - bias > closestDepth) ? 1.0 : 0.0;
}

void main()
{
    ivec3 id = ivec3(gl_GlobalInvocationID);
    if (any(greaterThanEqual(id, u_GridSize)))
        return;

    vec2 uv = (vec2(id.xy) + 0.5) / vec2(u_GridSize.xy);
    float jitterZ = FroxelNoise3D(id, u_FrameIndex);

    float sliceJittered = (float(id.z) + jitterZ) / float(u_GridSize.z);
    float sliceCenter = (float(id.z) + 0.5) / float(u_GridSize.z);

    float depthJittered = SliceToDepth(sliceJittered);
    float depthCenter = SliceToDepth(sliceCenter);

    vec4 viewRay4 = invProjection * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 viewRay = viewRay4.xyz / viewRay4.w;
    vec3 viewDir = viewRay / max(-viewRay.z, 1e-5);

    vec3 worldPos = (invView * vec4(viewDir * depthJittered, 1.0)).xyz;
    vec3 worldPosCenter = (invView * vec4(viewDir * depthCenter, 1.0)).xyz;
    vec3 rayDir = normalize(worldPos - camPos);

    float density = GetFogDensity(worldPos);
    vec4 result = vec4(0.0);

    if (density > 0.00001)
    {
        vec3 totalLight = u_FogColor * u_AmbientIntensity;

        if (hasDirectionalLight == 1)
        {
            vec3 L = normalize(-directionalLight.direction.xyz);
            float phase = HenyeyGreenstein(dot(rayDir, L), u_Anisotropy);
            float shadow = (directionalLight.direction.w > 0.5)
                ? SampleDirectionalShadowFast(worldPos, depthJittered, jitterZ * 6.2831853)
                : 0.0;
            vec3 sunColor = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.w;
            totalLight += sunColor * ((1.0 - shadow) * phase);
        }

        int numPoints = min(pointLightCount, MAX_POINT_LIGHTS);
        for (int i = 0; i < numPoints; ++i)
        {
            PointLight light = pointLights[i];
            vec3 toLight = light.position.xyz - worldPos;
            float dist2 = dot(toLight, toLight);
            float radius2 = light.radius * light.radius;
            if (dist2 >= radius2)
                continue;

            float invDist = inversesqrt(max(dist2, 1e-8));
            vec3 L = toLight * invDist;
            float attenuation = ComputeWindowedAttenuation(dist2, light.radius);
            float phase = HenyeyGreenstein(dot(rayDir, L), u_Anisotropy);
            float shadow = (light.shadowIndex >= 0)
                ? SamplePointShadowFast(light.shadowIndex, worldPos, light.position.xyz, light.radius, light.shadowBias)
                : 0.0;

            vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.w * attenuation;
            totalLight += radiance * ((1.0 - shadow) * phase);
        }

        int numSpots = min(spotLightCount, MAX_SPOT_LIGHTS);
        for (int i = 0; i < numSpots; ++i)
        {
            SpotLight light = spotLights[i];
            vec3 toLight = light.position.xyz - worldPos;
            float dist2 = dot(toLight, toLight);
            float radius = light.position.w;
            if (dist2 >= radius * radius)
                continue;

            float invDist = inversesqrt(max(dist2, 1e-8));
            vec3 L = toLight * invDist;
            float theta = dot(L, normalize(-light.direction.xyz));
            float outerCutoff = light.cutoffs.y;
            if (theta < outerCutoff)
                continue;

            float spotFactor = clamp((theta - outerCutoff) / max(0.0001, light.cutoffs.x - outerCutoff), 0.0, 1.0);
            float attenuation = ComputeWindowedAttenuation(dist2, radius) * spotFactor;
            float phase = HenyeyGreenstein(dot(rayDir, L), u_Anisotropy);

            int sIndex = int(light.direction.w);
            float shadow = (sIndex >= 0)
                ? SampleSpotShadowFast(sIndex, worldPos, light.lightSpaceMatrix, light.cutoffs.z)
                : 0.0;

            vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.w * attenuation;
            totalLight += radiance * ((1.0 - shadow) * phase);
        }

        vec3 scattering = density * totalLight * u_FogColor;
        float extinction = density * (u_Extinction + 0.0001);
        result = vec4(scattering, extinction);
    }

    if (u_HistoryValid)
    {
        vec4 prevClip = u_PrevViewProj * vec4(worldPosCenter, 1.0);
        vec3 prevViewPos = (u_PrevView * vec4(worldPosCenter, 1.0)).xyz;
        float prevDepth = -prevViewPos.z;

        if (prevClip.w > 0.0 && prevDepth >= u_FogNear && prevDepth <= u_FogFar)
        {
            vec2 prevUV = (prevClip.xy / prevClip.w) * 0.5 + 0.5;
            if (all(greaterThanEqual(prevUV, vec2(0.0))) && all(lessThanEqual(prevUV, vec2(1.0))))
            {
                float prevSlice = clamp(DepthToSlice(prevDepth), 0.0, 1.0);
                vec4 history = texture(u_PrevScattering, vec3(prevUV, prevSlice));
                result = mix(result, max(history, vec4(0.0)), u_TemporalBlend);
            }
        }
    }

    imageStore(u_CurrScattering, id, max(result, vec4(0.0)));
}
