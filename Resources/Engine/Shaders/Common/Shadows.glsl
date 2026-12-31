#ifndef SHADOWS_GLSL
#define SHADOWS_GLSL

#include "Constants.glsl"
#include "Dither.glsl"
#include "Lights.glsl"

const vec2 POISSON_DISK[16] = vec2[](
    vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725),
    vec2(-0.094184101, -0.92938870), vec2(0.34495938, 0.29387760),
    vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379),
    vec2(0.44323325, -0.97511554), vec2(0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188),
    vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590),
    vec2(0.19984126, 0.78641367), vec2(0.14383161, -0.14100790)
);

mat2 getShadowRotation(vec2 screenPos)
{
    float angle = GetDitherThreshold(screenPos) * TWO_PI;
    float s = sin(angle);
    float c = cos(angle);
    return mat2(c, -s, s, c);
}

int getShadowFilterMode()
{
    return shadowSettings & 0xFF;
}

int getShadowFilterQuality()
{
    return clamp((shadowSettings >> 8) & 0xFF, 0, 2);
}

float sampleShadowBilinear2DArray(sampler2DArray shadowMap, vec2 uv, float layer, float currentDepth, vec2 shadowMapSize, vec2 invShadowMapSize)
{
    vec2 texelPos = uv * shadowMapSize - 0.5;
    vec2 fracPart = fract(texelPos);
    vec2 gatherUV = (floor(texelPos) + 1.0) * invShadowMapSize;
    vec4 depths = textureGather(shadowMap, vec3(gatherUV, layer), 0);
    vec4 cmp = vec4(greaterThan(vec4(currentDepth), depths));
    return mix(mix(cmp.w, cmp.z, fracPart.x), mix(cmp.x, cmp.y, fracPart.x), fracPart.y);
}

float pcssPenumbra2DArray(sampler2DArray shadowMap, vec2 uv, float layer, float currentDepth, vec2 searchRadius, mat2 rot, int blockerSamples)
{
    float blockerSum = 0.0;
    int blockerCount = 0;

    for (int i = 0; i < blockerSamples; ++i)
    {
        vec2 offset = (rot * POISSON_DISK[i]) * searchRadius;
        float d = texture(shadowMap, vec3(uv + offset, layer)).r;
        if (d < currentDepth)
        {
            blockerSum += d;
            blockerCount++;
        }
    }

    if (blockerCount == 0)
        return -1.0;

    float avgBlocker = blockerSum / float(blockerCount);
    return clamp((currentDepth - avgBlocker) / max(avgBlocker, 0.001) * 12.0, 0.35, 3.0);
}

const vec2 PCF_DISK[16] = vec2[](
    vec2(0.48, 0.0), vec2(0.0, 0.82), vec2(0.63, 0.63), vec2(-0.44, 0.44),
    vec2(0.88, 0.36), vec2(-0.12, 0.29), vec2(0.27, 0.65), vec2(-0.71, 0.29),
    vec2(0.18, 0.13), vec2(-0.92, 0.08), vec2(0.49, 0.32), vec2(-0.31, 0.85),
    vec2(0.73, 0.10), vec2(-0.70, 0.64), vec2(-0.44, 0.10), vec2(0.32, 0.93)
);

float filterPairedPCF(sampler2DArray shadowMap, vec2 uv, float layer, float currentDepth,
    vec2 size, vec2 texel, vec2 radius, vec2 depthGradient, int pairs)
{
    float extraWeight = smoothstep(2.0, 5.0, max(radius.x * size.x, radius.y * size.y));
    int count = extraWeight > 0.0 ? 2 * pairs : pairs;
    float shadow = 0.0;
    for (int i = 0; i < count; ++i)
    {
        float weight = i < pairs ? 1.0 : extraWeight;
        vec2 offset = PCF_DISK[i] * radius;
        float slope = dot(depthGradient, offset);
        shadow += weight * sampleShadowBilinear2DArray(shadowMap, uv + offset, layer,
            currentDepth + slope, size, texel);
        shadow += weight * sampleShadowBilinear2DArray(shadowMap, uv - offset, layer,
            currentDepth - slope, size, texel);
    }
    return shadow / (float(2 * pairs) * (1.0 + extraWeight));
}

float filterShadow2DArray(
    sampler2DArray shadowMap,
    vec2 uv,
    float layer,
    float currentDepth,
    vec2 shadowMapSize,
    vec2 invShadowMapSize,
    vec2 filterRadiusUV,
    int sampleCount)
{
    if (getShadowFilterMode() == 0)
        return filterPairedPCF(shadowMap, uv, layer, currentDepth, shadowMapSize,
            invShadowMapSize, filterRadiusUV, vec2(0.0), max(2, sampleCount / 2));

    mat2 rot = getShadowRotation(gl_FragCoord.xy);
    int quality = getShadowFilterQuality();
    int blockerSamples = (quality == 0) ? 4 : ((quality == 1) ? 6 : 8);
    float penumbra = pcssPenumbra2DArray(shadowMap, uv, layer, currentDepth, filterRadiusUV * 2.5, rot, blockerSamples);
    if (penumbra < 0.0)
        return 0.0;
    filterRadiusUV *= penumbra;

    float shadow = 0.0;
    for (int i = 0; i < sampleCount; ++i)
    {
        vec2 offset = (rot * POISSON_DISK[i]) * filterRadiusUV;
        shadow += sampleShadowBilinear2DArray(shadowMap, uv + offset, layer, currentDepth, shadowMapSize, invShadowMapSize);
    }

    return shadow / float(sampleCount);
}

float directionalPCSS(sampler2DArray shadowMap, int cascadeIndex, vec3 coords,
    float currentDepth, vec3 normal, float angularRadius, vec2 size, int quality)
{
    mat3 axes = transpose(mat3(cascadeMatrices[cascadeIndex])) * 0.5;
    vec2 uvPerUnit = vec2(length(axes[0]), length(axes[1]));
    float depthPerUnit = max(length(axes[2]), 1e-7);
    float coneSlope = tan(radians(clamp(angularRadius, 0.0, 6.0)));
    vec2 texel = 1.0 / size;
    float layer = float(cascadeIndex);

    const float searchDistance = 3.0;
    vec2 searchUV = clamp(searchDistance * coneSlope * uvPerUnit, 2.0 * texel, 16.0 * texel);
    vec3 n = vec3(dot(normal, axes[0]), dot(normal, axes[1]), dot(normal, axes[2]));
    vec2 depthGradient = -n.xy * depthPerUnit * depthPerUnit /
        (uvPerUnit * uvPerUnit * min(n.z, -0.1 * depthPerUnit));
    const vec2 searchDisk[8] = vec2[](
        vec2(0.0), vec2(0.42, 0.0), vec2(-0.32, 0.55), vec2(-0.40, -0.69),
        vec2(0.45, 0.78), vec2(0.36, -0.62), vec2(-0.92, 0.0), vec2(0.0, -0.34)
    );
    int blockers = (quality == 0) ? 4 : ((quality == 1) ? 6 : 8);
    float gapSum = 0.0;
    float hits = 0.0;
    for (int i = 0; i < blockers; ++i)
    {
        vec2 offset = searchDisk[i] * searchUV;
        vec2 p = (coords.xy + offset) * size - 0.5;
        vec2 f = fract(p);
        vec4 depths = textureGather(shadowMap, vec3((floor(p) + 1.0) * texel, layer), 0);
        vec4 weights = vec4(1.0 - f.x, f.x, f.x, 1.0 - f.x)
                     * vec4(f.y, f.y, 1.0 - f.y, 1.0 - f.y);
        float slope = dot(depthGradient, offset);
        weights *= vec4(lessThan(depths, vec4(currentDepth + slope)));
        gapSum += dot(weights, vec4(coords.z + slope) - depths);
        hits += dot(weights, vec4(1.0));
    }
    if (hits == 0.0)
        return 0.0;

    float separation = gapSum / (hits * depthPerUnit);
    vec2 radius = min(separation * coneSlope * uvPerUnit, searchUV);
    int pairs = (quality == 0) ? 2 : ((quality == 1) ? 4 : 8);
    return filterPairedPCF(shadowMap, coords.xy, layer, currentDepth, size, texel,
        radius, depthGradient, pairs);
}

float sampleCascadeShadow(
    sampler2DArray shadowMap,
    int cascadeIndex,
    vec3 worldPos,
    vec3 normal,
    vec3 lightDir,
    float shadowBias,
    float normalBias,
    float blurRadius)
{
    float cascadeTexelScale = 1.0 + float(cascadeIndex) * 1.5;
    vec3 normalOffset = normal * (normalBias * cascadeTexelScale);
    vec4 fragPosLightSpace = cascadeMatrices[cascadeIndex] * vec4(worldPos + normalOffset, 1.0);

    vec3 projCoords = (fragPosLightSpace.xyz / fragPosLightSpace.w) * 0.5 + 0.5;
    if (projCoords.z < 0.0 || projCoords.z > 1.0 || any(lessThan(projCoords.xy, vec2(0.0))) || any(greaterThan(projCoords.xy, vec2(1.0))))
        return 0.0;

    float NdotL = max(dot(normal, lightDir), 0.0);
    float slopeBias = max(shadowBias * (1.0 - NdotL), shadowBias * 0.1) * (1.0 + float(cascadeIndex) * 0.5);
    float currentDepth = projCoords.z - slopeBias;

    vec2 shadowMapSize = vec2(textureSize(shadowMap, 0).xy);
    vec2 invShadowMapSize = 1.0 / max(shadowMapSize, vec2(1.0));

    if (blurRadius <= 0.0)
        return sampleShadowBilinear2DArray(shadowMap, projCoords.xy, float(cascadeIndex), currentDepth, shadowMapSize, invShadowMapSize);

    int quality = getShadowFilterQuality();
    int sampleCount = (cascadeIndex == 0)
        ? ((quality == 0) ? 4 : ((quality == 1) ? 8 : 16))
        : ((quality == 0) ? 2 : ((quality == 1) ? 4 : 8));

    if (getShadowFilterMode() == 1)
        return directionalPCSS(shadowMap, cascadeIndex, projCoords, currentDepth,
            normal, blurRadius, shadowMapSize, quality);
    vec2 filterRadiusUV = (blurRadius * (1.0 + float(cascadeIndex) * 0.25)) * invShadowMapSize;
    return filterShadow2DArray(shadowMap, projCoords.xy, float(cascadeIndex), currentDepth, shadowMapSize, invShadowMapSize, filterRadiusUV, sampleCount);
}

float calculateDirectionalShadow(sampler2DArray shadowMap, vec3 worldPos, vec3 normal, vec3 lightDir, float viewDepth, float shadowBias, float normalBias, float blurRadius)
{
    int numCascades = clamp(directionalLight.cascadeCount, 1, NUM_CASCADES);
    float maxDist = cascadeSplits[numCascades - 1];
    if (viewDepth >= maxDist)
        return 0.0;

    int cascadeIndex = numCascades - 1;
    for (int i = 0; i < numCascades - 1; ++i)
    {
        if (viewDepth < cascadeSplits[i])
        {
            cascadeIndex = i;
            break;
        }
    }

    float shadow = sampleCascadeShadow(shadowMap, cascadeIndex, worldPos, normal, lightDir, shadowBias, normalBias, blurRadius);

    if (cascadeIndex < numCascades - 1)
    {
        float splitDist = cascadeSplits[cascadeIndex];
        float prevDist = (cascadeIndex == 0) ? 0.0 : cascadeSplits[cascadeIndex - 1];
        float cascadeRange = splitDist - prevDist;
        float blendThreshold = splitDist - cascadeRange * 0.15;

        if (viewDepth > blendThreshold)
        {
            float blendFactor = clamp((viewDepth - blendThreshold) / max(0.0001, (splitDist - blendThreshold)), 0.0, 1.0);
            float nextShadow = sampleCascadeShadow(shadowMap, cascadeIndex + 1, worldPos, normal, lightDir, shadowBias, normalBias, blurRadius);
            shadow = mix(shadow, nextShadow, blendFactor);
        }
    }

    float fadeStart = maxDist * 0.85;
    if (viewDepth > fadeStart)
    {
        float fade = clamp((maxDist - viewDepth) / max(0.0001, (maxDist - fadeStart)), 0.0, 1.0);
        shadow *= fade;
    }

    return shadow;
}

float calculatePointLightShadow(samplerCubeArray pointShadowMap, int index, vec3 fragPos, vec3 lightPos, float farPlane, vec3 normal, float shadowBias, float blurRadius)
{
    vec3 toLight = lightPos - fragPos;
    float distToLight = length(toLight);
    if (distToLight < 0.0001 || distToLight > farPlane)
        return 0.0;

    vec3 L = toLight / distToLight;
    vec3 biasedFragPos = fragPos + normal * (shadowBias * 0.05);
    vec3 fragToLight = biasedFragPos - lightPos;
    float currentDepth = length(fragToLight);

    if (currentDepth > farPlane || currentDepth < 0.0001)
        return 0.0;

    float NdotL = max(dot(normal, L), 0.0);
    float bias = max(shadowBias * (1.0 - NdotL), shadowBias * 0.1);
    float shadowDepth = (currentDepth - bias) / farPlane;

    if (blurRadius <= 0.0)
    {
        float closestDepth = texture(pointShadowMap, vec4(fragToLight, float(index))).r;
        return (shadowDepth > closestDepth) ? 1.0 : 0.0;
    }

    vec3 dir = fragToLight / currentDepth;
    vec3 upRef = abs(dir.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(upRef, dir));
    vec3 bitangent = cross(dir, tangent);

    float cubeSize = float(textureSize(pointShadowMap, 0).x);
    float texelWorldSize = (2.0 * currentDepth) / max(cubeSize, 1.0);
    float filterRadius = texelWorldSize * (1.0 + blurRadius * 60.0);

    int filterMode = getShadowFilterMode();
    int quality = getShadowFilterQuality();

    mat2 rot = mat2(1.0);
    if (filterMode == 1)
    {
        int blockerSamples = (quality == 0) ? 4 : ((quality == 1) ? 6 : 8);
        rot = getShadowRotation(gl_FragCoord.xy);
        float blockerSum = 0.0;
        int blockerCount = 0;
        float searchRadius = filterRadius * 2.0;

        for (int i = 0; i < blockerSamples; ++i)
        {
            vec2 disk = (rot * POISSON_DISK[i]) * searchRadius;
            vec3 sampleDir = fragToLight + tangent * disk.x + bitangent * disk.y;
            float d = texture(pointShadowMap, vec4(sampleDir, float(index))).r;
            if (d < shadowDepth)
            {
                blockerSum += d;
                blockerCount++;
            }
        }

        if (blockerCount == 0)
            return 0.0;

        float avgBlocker = blockerSum / float(blockerCount);
        float penumbra = clamp((shadowDepth - avgBlocker) / max(avgBlocker, 0.001) * 8.0, 0.35, 2.5);
        filterRadius *= penumbra;
    }

    int sampleCount = (currentDepth < farPlane * 0.45)
        ? ((quality == 0) ? 4 : ((quality == 1) ? 8 : 16))
        : ((quality == 0) ? 4 : ((quality == 1) ? 6 : 8));

    if (filterMode == 0)
    {
        int pairs = sampleCount / 2;
        float extraWeight = smoothstep(2.0, 5.0, filterRadius / texelWorldSize);
        int count = extraWeight > 0.0 ? 2 * pairs : pairs;
        float sum = 0.0;
        for (int i = 0; i < count; ++i)
        {
            float weight = i < pairs ? 1.0 : extraWeight;
            vec2 tap = PCF_DISK[i] * filterRadius;
            vec3 offset = tangent * tap.x + bitangent * tap.y;
            float a = textureLod(pointShadowMap, vec4(fragToLight + offset, float(index)), 0.0).r;
            float b = textureLod(pointShadowMap, vec4(fragToLight - offset, float(index)), 0.0).r;
            sum += weight * (float(shadowDepth > a) + float(shadowDepth > b));
        }
        return sum / (float(sampleCount) * (1.0 + extraWeight));
    }

    float shadow = 0.0;
    for (int i = 0; i < sampleCount; ++i)
    {
        vec2 disk = (rot * POISSON_DISK[i]) * filterRadius;
        vec3 sampleDir = fragToLight + tangent * disk.x + bitangent * disk.y;
        float closestDepth = texture(pointShadowMap, vec4(sampleDir, float(index))).r;
        shadow += (shadowDepth > closestDepth) ? 1.0 : 0.0;
    }

    return shadow / float(sampleCount);
}

float calculateSpotLightShadow(sampler2DArray spotShadowMap, int shadowIndex, vec3 worldPos, mat4 lightSpaceMatrix, vec3 normal, float shadowBias, float blurRadius)
{
    vec3 normalOffset = normal * (shadowBias * 0.5);
    vec4 fragPosLightSpace = lightSpaceMatrix * vec4(worldPos + normalOffset, 1.0);
    if (fragPosLightSpace.w <= 0.0)
        return 0.0;

    vec3 projCoords = (fragPosLightSpace.xyz / fragPosLightSpace.w) * 0.5 + 0.5;
    if (projCoords.z < 0.0 || projCoords.z > 1.0 || any(lessThan(projCoords.xy, vec2(0.0))) || any(greaterThan(projCoords.xy, vec2(1.0))))
        return 0.0;

    float currentDepth = projCoords.z - shadowBias;
    vec2 shadowMapSize = vec2(textureSize(spotShadowMap, 0).xy);
    vec2 invShadowMapSize = 1.0 / max(shadowMapSize, vec2(1.0));

    if (blurRadius <= 0.0)
        return sampleShadowBilinear2DArray(spotShadowMap, projCoords.xy, float(shadowIndex), currentDepth, shadowMapSize, invShadowMapSize);

    int quality = getShadowFilterQuality();
    int sampleCount = (projCoords.z < 0.4)
        ? ((quality == 0) ? 4 : ((quality == 1) ? 8 : 16))
        : ((quality == 0) ? 2 : ((quality == 1) ? 4 : 8));

    vec2 filterRadiusUV = blurRadius * invShadowMapSize;
    return filterShadow2DArray(spotShadowMap, projCoords.xy, float(shadowIndex), currentDepth, shadowMapSize, invShadowMapSize, filterRadiusUV, sampleCount);
}

#endif
