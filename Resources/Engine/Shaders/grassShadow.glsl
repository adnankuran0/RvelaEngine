#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aTexCoords;

#include "Common/GrassCommon.glsl"

uniform mat4 lightSpaceMatrix;
uniform float u_Time;
uniform vec2 u_WindDir;
uniform float u_WindStrength;
uniform float u_WindSpeed;
uniform bool u_AlignToNormal;
uniform float u_MeshHeight;
uniform float u_TiltRandomness;

out vec2 v_UV;
out float v_Fade;

void main()
{
    GrassVertexResult gv = EvaluateGrassVertex(
        b_Instances[gl_InstanceID], aPos, vec3(0.0, 1.0, 0.0),
        u_AlignToNormal, u_MeshHeight, u_TiltRandomness,
        u_Time, u_WindDir, u_WindStrength, u_WindSpeed
    );

    v_Fade = gv.fade;
    v_UV = aTexCoords * u_GrassUVScale + u_GrassUVOffset;
    gl_Position = lightSpaceMatrix * vec4(gv.worldPos, 1.0);
}

#shader fragment
#version 460 core

#include "Common/Dither.glsl"

in vec2 v_UV;
in float v_Fade;

layout(binding = 0) uniform sampler2D u_GrassAlbedo;
uniform vec4 u_GrassColor;
uniform bool u_UseAlbedoMap;
uniform float u_AlphaCutoff;

void main()
{
    if (v_Fade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_Fade)
        discard;

    if (u_UseAlbedoMap && texture(u_GrassAlbedo, v_UV).a * u_GrassColor.a < u_AlphaCutoff)
        discard;
}
