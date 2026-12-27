#ifndef FOLIAGE_BEND_GLSL
#define FOLIAGE_BEND_GLSL

#define MAX_FOLIAGE_BENDERS 32

struct FoliageBenderGPU
{
    vec4 posRadius;    // xyz = world feet pos, w = bend radius
    vec4 dirHeightStr; // xy = horizontal motion direction * speedWeight, z = height, w = strength
};

layout(std140, binding = 5) uniform FoliageBendData
{
    int u_FoliageBenderCount;
    int _fbPad0;
    int _fbPad1;
    int _fbPad2;
    FoliageBenderGPU u_FoliageBenders[MAX_FOLIAGE_BENDERS];
};

vec2 EvaluateFoliageBend(vec3 grassBasePos, float bladeHeight, float protoBendStrength)
{
    if (protoBendStrength <= 0.001 || u_FoliageBenderCount <= 0)
        return vec2(0.0);

    vec2 totalBend = vec2(0.0);
    int count = min(u_FoliageBenderCount, MAX_FOLIAGE_BENDERS);
    float bladeTopY = grassBasePos.y + max(0.15, bladeHeight);

    for (int i = 0; i < count; ++i)
    {
        vec4 pr = u_FoliageBenders[i].posRadius;
        vec4 dhs = u_FoliageBenders[i].dirHeightStr;

        float radius = pr.w;
        float strength = dhs.w;
        if (radius <= 0.001 || strength <= 0.001)
            continue;

        vec2 deltaXZ = grassBasePos.xz - pr.xz;
        float distSq = dot(deltaXZ, deltaXZ);
        float radiusSq = radius * radius;
        if (distSq >= radiusSq)
            continue;

        float feetY = pr.y;
        float headY = feetY + max(0.25, dhs.z);
        float belowFoot = smoothstep(feetY - 0.65, feetY - 0.05, bladeTopY);
        float aboveHead = 1.0 - smoothstep(headY - 0.15, headY + 0.45, grassBasePos.y);
        float vertWeight = belowFoot * aboveHead;
        if (vertWeight <= 0.001)
            continue;

        float dist = sqrt(distSq);
        float normDist = dist / radius;
        float falloff = 1.0 - normDist;
        falloff = falloff * falloff * (3.0 - 2.0 * falloff);

        vec2 radialDir;
        if (dist > 0.001)
        {
            radialDir = deltaXZ / dist;
        }
        else
        {
            float biasLen = length(dhs.xy);
            radialDir = (biasLen > 0.001) ? (dhs.xy / biasLen) : vec2(1.0, 0.0);
        }

        vec2 pushDir = radialDir + dhs.xy * 0.65;
        float pushLen = length(pushDir);
        pushDir = (pushLen > 0.001) ? (pushDir / pushLen) : radialDir;

        totalBend += pushDir * (falloff * vertWeight * strength);
    }

    totalBend *= protoBendStrength;
    float mag = length(totalBend);
    if (mag > 0.0001)
    {
        float clampedMag = 1.0 - exp(-mag * 1.65);
        totalBend = (totalBend / mag) * clampedMag;
    }
    return totalBend;
}

#endif
