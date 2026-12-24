#shader vertex
#version 460 core
#extension GL_ARB_shader_viewport_layer_array : require
#include "Common/ImpostorViews.glsl"
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec3 aTangent;
layout(location=3) in vec2 aUV;
uniform vec4 u_Bounds;
uniform int u_FirstSlice;
uniform mat4 u_Local;
uniform vec4 u_UV;
out vec2 uv;
out vec3 n, t;
void main()
{
    int slice = u_FirstSlice + gl_InstanceID;
    gl_Layer = gl_InstanceID;
    vec3 p = (u_Local * vec4(aPos,1)).xyz - u_Bounds.xyz;
    vec3 q = transpose(impostorBasis(slice)) * p / u_Bounds.w;
    gl_Position = vec4(q.xy, -q.z, 1);
    uv = aUV * u_UV.xy + u_UV.zw;
    n = transpose(inverse(mat3(u_Local))) * aNormal;
    t = mat3(u_Local) * aTangent;
}
#shader fragment
#version 460 core
in vec2 uv;
in vec3 n, t;
layout(location=0) out vec4 color;
layout(location=1) out vec4 normalDepth;
layout(location=2) out vec4 surface;
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D armTex;
layout(binding=3) uniform sampler2D aoTex;
layout(binding=4) uniform sampler2D roughTex;
layout(binding=5) uniform sampler2D metalTex;
uniform int u_Maps;
uniform vec4 u_Color, u_ARM;
uniform float u_Cutoff;
uniform bool u_Toon;
void main()
{
    vec4 c = u_Color;
    if ((u_Maps & 1) != 0) c *= texture(albedoTex, uv);
    if (c.a < u_Cutoff) discard;
    vec3 N = normalize(n);
    vec3 T = t - N * dot(t,N);
    if ((u_Maps & 2) != 0 && dot(T,T) > 1e-8)
    {
        T = normalize(T);
        vec2 xy = (texture(normalTex, uv).rg * 2.0 - 1.0) * u_ARM.w;
        N = normalize(mat3(T,cross(N,T),N) * vec3(xy,sqrt(max(0.0,1.0-dot(xy,xy)))));
    }
    vec3 arm = u_ARM.xyz;
    if ((u_Maps & 4) != 0) arm *= texture(armTex,uv).rgb;
    else
    {
        if ((u_Maps & 16) != 0) arm.y *= texture(roughTex,uv).r;
        if ((u_Maps & 32) != 0) arm.z = texture(metalTex,uv).r;
    }
    if ((u_Maps & 8) != 0) arm.x = texture(aoTex,uv).r;
    color = vec4(c.rgb,1);
    normalDepth = vec4((gl_FrontFacing ? N : -N) * 0.5 + 0.5, gl_FragCoord.z);
    surface = vec4(arm, u_Toon ? 1.0 : 0.0);
}
