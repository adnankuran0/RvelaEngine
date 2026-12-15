#shader compute
#version 460 core

layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;

#include "Common/Depth.glsl"

layout(binding = 0) uniform sampler2D u_DepthTexture;

layout(std430, binding = 0) buffer DoFAutoFocusBuffer {
    float b_FocusDistance;
    float b_TargetDistance;
    float b_Padding0;
    float b_Padding1;
};

uniform float u_NearPlane;
uniform float u_FarPlane;
uniform float u_DeltaTime;
uniform float u_Speed;
uniform int u_Reset;

void main()
{
    float depth = texture(u_DepthTexture, vec2(0.5, 0.5)).r;
    float targetDist = (depth >= 0.99999) ? u_FarPlane : LinearizeDepth(depth, u_NearPlane, u_FarPlane);
    targetDist = clamp(targetDist, u_NearPlane, u_FarPlane);

    if (u_Reset != 0)
    {
        b_FocusDistance = targetDist;
    }
    else
    {
        float alpha = 1.0 - exp(-max(u_Speed, 0.01) * max(u_DeltaTime, 0.0001));
        b_FocusDistance += (targetDist - b_FocusDistance) * alpha;
    }

    b_TargetDistance = targetDist;
}
