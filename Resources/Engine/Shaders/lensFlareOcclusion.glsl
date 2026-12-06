#shader compute
#version 460 core

layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;

layout(binding = 0) uniform sampler2D u_DepthTexture;

struct FlareLightData
{
    vec2 uv;
    float depth;
    float scale;
    vec3 color;
    uint lightID;
    float edgeFade;
    float isDirectional;
    uint slotIndex;
    float _pad;
};

struct FlareVisibilityData
{
    uint lightID;
    float visibility;
    float _pad0;
    float _pad1;
};

layout(std430, binding = 0) readonly buffer FlareLightBuffer
{
    FlareLightData b_Lights[];
};

layout(std430, binding = 1) buffer FlareVisibilityBuffer
{
    FlareVisibilityData b_Vis[];
};

uniform uint u_LightCount;
uniform float u_DeltaTime;
uniform float u_FadeSpeed;
uniform float u_AspectRatio;

const int SAMPLE_COUNT = 21;
const float GOLDEN_ANGLE = 2.39996323;

void main()
{
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= u_LightCount)
        return;

    FlareLightData light = b_Lights[idx];
    uint slot = light.slotIndex;

    float visibleSamples = 0.0;
    float validSamples = 0.0;
    float baseRadius = 0.018;
    vec2 aspectScale = vec2(1.0 / max(u_AspectRatio, 0.001), 1.0);

    for (int i = 0; i < SAMPLE_COUNT; ++i)
    {
        float r = sqrt((float(i) + 0.5) / float(SAMPLE_COUNT)) * baseRadius;
        float theta = float(i) * GOLDEN_ANGLE;
        vec2 offset = vec2(cos(theta), sin(theta)) * r * aspectScale;
        vec2 sampleUV = light.uv + offset;

        if (sampleUV.x < 0.0 || sampleUV.x > 1.0 || sampleUV.y < 0.0 || sampleUV.y > 1.0)
            continue;

        validSamples += 1.0;
        float sceneDepth = texture(u_DepthTexture, sampleUV).r;

        if (light.isDirectional > 0.5)
        {
            if (sceneDepth >= 0.99995)
                visibleSamples += 1.0;
        }
        else
        {
            if (sceneDepth >= light.depth - 0.0005)
                visibleSamples += 1.0;
        }
    }

    float targetVis = (validSamples > 0.0) ? (visibleSamples / validSamples) : 0.0;

    float prevVis = targetVis;
    if (b_Vis[slot].lightID == light.lightID)
    {
        prevVis = b_Vis[slot].visibility;
    }
    else
    {
        b_Vis[slot].lightID = light.lightID;
    }

    float t = clamp(u_DeltaTime * u_FadeSpeed, 0.0, 1.0);
    b_Vis[slot].visibility = mix(prevVis, targetVis, t);
}
