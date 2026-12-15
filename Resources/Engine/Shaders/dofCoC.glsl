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

#include "Common/Depth.glsl"

out float FragCoC;
in vec2 TexCoords;

layout(binding = 0) uniform sampler2D u_DepthTexture;

layout(std430, binding = 0) readonly buffer DoFAutoFocusBuffer {
    float b_FocusDistance;
    float b_TargetDistance;
    float b_Padding0;
    float b_Padding1;
};

uniform float u_NearPlane;
uniform float u_FarPlane;
uniform float u_FocusDistance;
uniform float u_FocusRange;
uniform float u_NearTransition;
uniform float u_FarTransition;
uniform int u_UseAutoFocus;

void main()
{
    float depth = texture(u_DepthTexture, TexCoords).r;
    float linearDepth = (depth >= 0.99999) ? u_FarPlane : LinearizeDepth(depth, u_NearPlane, u_FarPlane);

    float focusDistance = (u_UseAutoFocus != 0) ? b_FocusDistance : u_FocusDistance;
    float halfRange = max(u_FocusRange * 0.5, 0.0);
    float nearStart = focusDistance - halfRange;
    float farStart = focusDistance + halfRange;

    float coc = 0.0;
    if (linearDepth < nearStart)
    {
        coc = -clamp((nearStart - linearDepth) / max(u_NearTransition, 0.001), 0.0, 1.0);
    }
    else if (linearDepth > farStart)
    {
        coc = clamp((linearDepth - farStart) / max(u_FarTransition, 0.001), 0.0, 1.0);
    }

    FragCoC = coc;
}
