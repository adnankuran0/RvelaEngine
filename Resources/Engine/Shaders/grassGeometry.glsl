#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"
#include "Common/GrassCommon.glsl"

uniform float u_Time;
uniform vec2 u_WindDir;
uniform float u_WindStrength;
uniform float u_WindSpeed;
uniform bool u_AlignToNormal;
uniform float u_MeshHeight;
uniform float u_TiltRandomness;

out vec3 v_WorldNormal;
out vec2 v_UV;
out float v_Fade;

void main()
{
    GrassVertexResult gv = EvaluateGrassVertex(
        b_Instances[gl_InstanceID], aPos, aNormal,
        u_AlignToNormal, u_MeshHeight, u_TiltRandomness,
        u_Time, u_WindDir, u_WindStrength, u_WindSpeed
    );

    v_WorldNormal = gv.worldNormal;
    v_Fade = gv.fade;
    v_UV = aTexCoords * u_GrassUVScale + u_GrassUVOffset;
    gl_Position = projection * view * vec4(gv.worldPos, 1.0);
}

#shader fragment
#version 460 core

#include "Common/Camera.glsl"
#include "Common/Dither.glsl"

in vec3 v_WorldNormal;
in vec2 v_UV;
in float v_Fade;

#ifdef RV_OVERDRAW
layout(location = 0) out vec4 o_Overdraw;
#else
layout(location = 0) out vec3 gNormal;
layout(location = 1) out float gRoughness;
layout(location = 2) out float gMetallic;
layout(location = 3) out uint gEntityID;
#endif

layout(binding = 0) uniform sampler2D u_GrassAlbedo;
uniform vec4 u_GrassColor;
uniform bool u_UseAlbedoMap;
uniform float u_AlphaCutoff;
uniform uint u_EntityID;

void main()
{
    if (v_Fade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_Fade)
        discard;

    if (u_UseAlbedoMap && texture(u_GrassAlbedo, v_UV).a * u_GrassColor.a < u_AlphaCutoff)
        discard;

#ifdef RV_OVERDRAW
    o_Overdraw = vec4(1.0, 0.0, 0.0, 0.0);
#else
    gNormal = normalize(mat3(view) * normalize(v_WorldNormal));
    gRoughness = 0.88;
    gMetallic = 0.0;
    gEntityID = u_EntityID;
#endif
}
