#shader vertex
#version 460 core

layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

void main()
{
    TexCoords = aTexCoords;
    gl_Position = vec4(aPos.xy, 0.0, 1.0);
}

#shader fragment
#version 460 core

out vec4 FragColor;
in vec2 TexCoords;

layout(binding = 0) uniform sampler2D u_ScreenTexture;
layout(binding = 1) uniform sampler2D u_DepthTexture;
layout(binding = 2) uniform sampler2D u_VelocityTexture;

uniform vec2 u_TexelSize;
uniform float u_Intensity;
uniform int u_Samples;
uniform float u_MaxVelocity;
uniform float u_NearPlane;
uniform float u_FarPlane;

float InterleavedGradientNoise(vec2 screenPos)
{
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(screenPos, magic.xy)));
}

float LinearizeDepth(float depth)
{
    float z = depth * 2.0 - 1.0;
    return (2.0 * u_NearPlane * u_FarPlane) / max(u_FarPlane + u_NearPlane - z * (u_FarPlane - u_NearPlane), 1e-5);
}

void main()
{
    float centerDepth = texture(u_DepthTexture, TexCoords).r;
    bool isSky = (centerDepth >= 0.99999);

    // 3x3 max-velocity dilation for clean silhouette motion blur
    vec2 velocity = texture(u_VelocityTexture, TexCoords).rg;
    float maxSpeedSq = dot(velocity, velocity);
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            if (x == 0 && y == 0) continue;
            vec2 v = texture(u_VelocityTexture, TexCoords + vec2(float(x), float(y)) * u_TexelSize * 2.0).rg;
            float sSq = dot(v, v);
            if (sSq > maxSpeedSq)
            {
                maxSpeedSq = sSq;
                velocity = v;
            }
        }
    }

    velocity *= u_Intensity;
    if (isSky)
    {
        velocity *= 0.5;
    }

    float speed = length(velocity);
    if (speed < 0.0002)
    {
        FragColor = texture(u_ScreenTexture, TexCoords);
        return;
    }

    float maxVel = max(u_MaxVelocity, 0.001);
    float compressedSpeed = maxVel * (1.0 - exp(-speed / maxVel));
    velocity = (velocity / speed) * compressedSpeed;

    float centerLinearDepth = LinearizeDepth(centerDepth);
    float jitter = InterleavedGradientNoise(gl_FragCoord.xy);
    int sampleCount = clamp(u_Samples, 4, 32);

    vec4 totalColor = texture(u_ScreenTexture, TexCoords);
    float totalWeight = 1.0;

    for (int i = 0; i < sampleCount; ++i)
    {
        float t = (float(i) + jitter) / float(sampleCount) - 0.5;
        vec2 sampleUV = clamp(TexCoords + velocity * t, vec2(0.001), vec2(0.999));

        float distFromCenter = abs(t) * 2.0;
        float weight = 1.0 - 0.5 * distFromCenter;

        if (!isSky)
        {
            float sampleDepth = texture(u_DepthTexture, sampleUV).r;
            float sampleLinearDepth = LinearizeDepth(sampleDepth);
            float depthDiff = centerLinearDepth - sampleLinearDepth;

            // Soft depth-aware weighting to reduce foreground/background bleeding
            float fgWeight = smoothstep(0.0, max(centerLinearDepth * 0.15, 0.1), depthDiff);
            vec2 sampleVel = texture(u_VelocityTexture, sampleUV).rg * u_Intensity;
            float sampleSpeed = length(sampleVel);
            float velMatch = smoothstep(0.0, speed * 0.5 + 1e-4, sampleSpeed);

            weight *= mix(1.0, max(velMatch, 0.15), fgWeight);
        }

        totalColor += texture(u_ScreenTexture, sampleUV) * weight;
        totalWeight += weight;
    }

    FragColor = totalColor / max(totalWeight, 0.0001);
}
