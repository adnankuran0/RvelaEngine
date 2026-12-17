#shader vertex
#version 460 core

#include "Common/FullscreenQuad.glsl"

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main()
{
    OutputFullscreenQuad(aPos, aTexCoords, TexCoords);
}

#shader fragment
#version 460 core

out float FragColor;
in vec2 TexCoords;

#include "Common/Camera.glsl"
#include "Common/Constants.glsl"
#include "Common/Depth.glsl"

layout(binding = 0) uniform sampler2D gNormal;
layout(binding = 1) uniform sampler2D gDepth;

uniform float radius = 1.0;
uniform float bias = 0.025;
uniform float intensity = 1.0;
uniform vec2 u_TargetResolution;
uniform int u_SliceCount = 3;
uniform int u_StepCount = 3;
uniform float u_TemporalNoiseOffset = 0.0;

float FastACos(float inX)
{
    float x = abs(inX);
    float res = -0.156583 * x + HALF_PI;
    res *= sqrt(max(0.0, 1.0 - x));
    return (inX >= 0.0) ? res : PI - res;
}

float Bayer2x2(vec2 screenPos)
{
    ivec2 p = ivec2(screenPos) & 1;
    const float bayer[4] = float[4](0.0, 0.5, 0.75, 0.25);
    return bayer[p.x + p.y * 2];
}

void UpdateHorizon(
    vec2 sampleUV,
    vec3 fragPos,
    vec3 geomNormal,
    vec3 viewDir,
    float radiusSq,
    float invRadius,
    float effectiveBias,
    float lowHorizonCos,
    inout float horizonCos)
{
    if (sampleUV.x < 0.0 || sampleUV.x > 1.0 || sampleUV.y < 0.0 || sampleUV.y > 1.0)
        return;

    float sampleDepth = texture(gDepth, sampleUV).r;
    if (sampleDepth >= 0.999999)
        return;

    vec3 samplePos = ReconstructViewPos(sampleUV, sampleDepth, invProjection);
    vec3 delta = samplePos - fragPos;
    float distSq = dot(delta, delta);
    if (distSq <= 0.0001 || distSq > radiusSq)
        return;

    float invDist = inversesqrt(distSq);
    vec3 horizonVec = delta * invDist;
    float nDotD = dot(geomNormal, horizonVec);
    if (nDotD > effectiveBias)
    {
        float dist = distSq * invDist;
        float distFactor = dist * invRadius;
        float weight = clamp(1.0 - distFactor * distFactor, 0.0, 1.0);
        weight *= weight;
        float shc = mix(lowHorizonCos, dot(horizonVec, viewDir), weight);
        horizonCos = max(horizonCos, shc);
    }
}

void main()
{
    float depth = texture(gDepth, TexCoords).r;
    if (depth >= 0.999999)
    {
        FragColor = 1.0;
        return;
    }

    vec3 fragPos = ReconstructViewPos(TexCoords, depth, invProjection);
    vec3 viewDir = -normalize(fragPos);

    vec3 dX = dFdx(fragPos);
    vec3 dY = dFdy(fragPos);
    vec3 geomNormal = vec3(0.0);
    float lenXSq = dot(dX, dX);
    float lenYSq = dot(dY, dY);
    if (lenXSq > 1e-12 && lenYSq > 1e-12)
    {
        geomNormal = cross(dX * inversesqrt(lenXSq), dY * inversesqrt(lenYSq));
    }
    if (dot(geomNormal, geomNormal) > 1e-6)
    {
        geomNormal = normalize(geomNormal);
        if (dot(geomNormal, viewDir) < 0.0)
            geomNormal = -geomNormal;
    }
    else
    {
        vec3 rawN = texture(gNormal, TexCoords).rgb;
        geomNormal = (dot(rawN, rawN) > 1e-6) ? normalize(rawN) : viewDir;
    }

    int sliceCount = max(1, u_SliceCount);
    int stepCount = max(1, u_StepCount);
    float invSliceCount = 1.0 / float(sliceCount);
    float invStepCount = 1.0 / float(stepCount);
    float safeRadius = max(radius, 0.01);
    float radiusSq = safeRadius * safeRadius;
    float invRadius = 1.0 / safeRadius;

    float radiusUV = (safeRadius * projection[1][1]) / (2.0 * max(-fragPos.z, 0.1));
    radiusUV = clamp(radiusUV, 8.0 / u_TargetResolution.y, 0.25);

    float minStepUV = 3.5 / u_TargetResolution.y;
    vec2 aspectScale = vec2(windowSize.y / max(windowSize.x, 1.0), 1.0);

    float bayerVal = fract(Bayer2x2(gl_FragCoord.xy) + u_TemporalNoiseOffset);
    float stepJitter = (bayerVal - 0.5) * 0.5;
    float sliceStep = PI * invSliceCount;
    float sliceDither = (bayerVal - 0.5) * sliceStep;
    float effectiveBias = max(bias, 0.04);

    float totalVisibility = 0.0;

    for (int s = 0; s < sliceCount; ++s)
    {
        float sliceAngle = float(s) * sliceStep + sliceDither;
        vec2 dir2D = vec2(cos(sliceAngle), sin(sliceAngle));
        vec2 dirUV = dir2D * aspectScale;

        vec3 sliceDir = vec3(dir2D, 0.0);
        vec3 orthoDir = sliceDir - dot(sliceDir, viewDir) * viewDir;
        vec3 axisVec = normalize(cross(orthoDir, viewDir));
        vec3 projNormal = geomNormal - axisVec * dot(geomNormal, axisVec);
        float projNormalLen = length(projNormal);

        if (projNormalLen < 0.001)
        {
            totalVisibility += 1.0;
            continue;
        }

        projNormal /= projNormalLen;

        float signNorm = sign(dot(orthoDir, projNormal));
        float cosNorm = clamp(dot(projNormal, viewDir), 0.0, 1.0);
        float n = signNorm * FastACos(cosNorm);
        float sinN = sin(n);

        float lowHorizonCos0 = cos(n + HALF_PI);
        float lowHorizonCos1 = cos(n - HALF_PI);

        float horizonCos0 = lowHorizonCos0;
        float horizonCos1 = lowHorizonCos1;

        for (int step = 0; step < stepCount; ++step)
        {
            float stepFrac = (float(step) + 0.5 + stepJitter) * invStepCount;
            float sDist = minStepUV + (radiusUV - minStepUV) * (stepFrac * stepFrac);
            vec2 sampleOffset = sDist * dirUV;

            UpdateHorizon(TexCoords + sampleOffset, fragPos, geomNormal, viewDir, radiusSq, invRadius, effectiveBias, lowHorizonCos0, horizonCos0);
            UpdateHorizon(TexCoords - sampleOffset, fragPos, geomNormal, viewDir, radiusSq, invRadius, effectiveBias, lowHorizonCos1, horizonCos1);
        }

        float h0 = -FastACos(clamp(horizonCos1, -1.0, 1.0));
        float h1 =  FastACos(clamp(horizonCos0, -1.0, 1.0));

        float iarc0 = (cosNorm + 2.0 * h0 * sinN - cos(2.0 * h0 - n)) * 0.25;
        float iarc1 = (cosNorm + 2.0 * h1 * sinN - cos(2.0 * h1 - n)) * 0.25;

        float unoccludedArc = cosNorm + n * sinN;
        totalVisibility += clamp((iarc0 + iarc1) / max(unoccludedArc, 0.001), 0.0, 1.0);
    }

    float ao = clamp(totalVisibility * invSliceCount, 0.0, 1.0);
    FragColor = pow(max(ao, 1e-5), max(intensity, 0.0));
}
