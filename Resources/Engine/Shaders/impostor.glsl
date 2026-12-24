#shader vertex
#version 460 core
#include "Common/Camera.glsl"
#include "Common/ImpostorViews.glsl"
invariant gl_Position;
struct Card { mat4 model; vec4 fade; uvec4 ids; };
layout(std430,binding=4) readonly buffer Cards { Card cards[]; };
uniform vec4 u_Bounds;
out vec3 planePos;
out vec3 viewCoord[4];
flat out vec4 viewStep[4];
flat out vec4 weights;
flat out float parallax;
flat out vec3 depthAxis;
flat out mat3 normalBasis;
flat out vec2 fadeRange;
flat out uint entity;
flat out uint shadowFlag;
void main()
{
    Card card = cards[gl_InstanceID];
    mat3 m = mat3(card.model);
    vec3 center = (card.model * vec4(u_Bounds.xyz,1)).xyz;
    mat3 invM = inverse(m);
    vec3 dir = normalize(invM * (camPos-center));
    vec3 up = abs(dir.y) < 0.9999 ? vec3(0,1,0) : vec3(0,0,1);
    vec3 right = normalize(cross(up,dir));
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vec2 xy = corner * 2.0 - 1.0;
    vec3 local = right * xy.x + cross(dir,right) * xy.y;
    planePos = center + m * local * u_Bounds.w;
    depthAxis = m * dir * u_Bounds.w;
    float pixels = length(depthAxis) * abs(projection[1][1]) * windowSize.y /
        max(length(camPos-center), 0.001);
    parallax = card.ids.z != 0u ? smoothstep(20.0, 48.0, pixels) : 0.0;
    vec2 grid = impostorGrid(dir);
    vec2 f = fract(grid);
    weights = vec4(1.0-f.x,f.x,1.0-f.x,f.x) * vec4(1.0-f.y,1.0-f.y,f.y,f.y);
    for (int i = 0; i < 4; ++i)
    {
        int slice = impostorSlice(ivec2(floor(grid)) + ivec2(i & 1,i >> 1));
        mat3 toView = transpose(impostorBasis(slice));
        vec3 axis = toView * dir;
        float invZ = 1.0 / max(axis.z,0.25);
        viewCoord[i] = toView * local;
        viewStep[i] = vec4(axis.xy * (0.5 * invZ),invZ,float(slice));
    }
    normalBasis = transpose(invM);
    fadeRange = card.fade.xy;
    entity = card.ids.x;
    shadowFlag = card.ids.y;
    gl_Position = projection * view * vec4(planePos,1);
}
#shader fragment
#version 460 core
#include "Common/Camera.glsl"
#include "Common/Dither.glsl"
in vec3 planePos;
in vec3 viewCoord[4];
flat in vec4 viewStep[4];
flat in vec4 weights;
flat in float parallax;
flat in vec3 depthAxis;
flat in mat3 normalBasis;
flat in vec2 fadeRange;
flat in uint entity;
flat in uint shadowFlag;
layout(binding=0) uniform sampler2DArray colors;
layout(binding=1) uniform sampler2DArray normals;
layout(binding=2) uniform sampler2DArray materials;
#ifdef RV_IMPOSTOR_LIT
#include "Common/Lighting.glsl"
uniform bool u_CardWireframe;
out vec4 FragColor;
uniform vec3 toonShadeColor;
uniform float toonThreshold;
uniform float toonSmoothness;
uniform float toonSpecularStrength;
uniform vec3 toonRimColor;
uniform float toonRimStrength;

uniform vec3 ambientColor;
uniform float ambientIntensity;

layout(binding = 6) uniform sampler2DArray shadowMap;
layout(binding = 7) uniform samplerCubeArray pointShadowMap;
layout(binding = 13) uniform sampler2DArray spotShadowMap;

layout(binding = 8) uniform samplerCube irradianceMap;
layout(binding = 9) uniform samplerCube prefilterMap;
layout(binding = 10) uniform sampler2D brdfLUT;

layout(binding = 11) uniform sampler2D ssaoTexture;
uniform bool useSSAO;

layout(binding = 17) uniform sampler2D contactShadowTexture;
uniform bool useContactShadows;

uniform bool useIBL;
uniform float iblIntensity;

#elif defined(RV_OVERDRAW)
out vec4 FragColor;
#else
layout(location=0) out vec3 gNormal;
layout(location=1) out float gRoughness;
layout(location=2) out float gMetallic;
layout(location=3) out uint gEntityID;
#endif

void main()
{
#ifdef RV_IMPOSTOR_LIT
    // Show the entire two-triangle card, including its transparent border.
    if (u_CardWireframe)
    {
#if !defined(RV_IMPOSTOR_FAST) && !defined(RV_IMPOSTOR_PLANE)
        gl_FragDepth = gl_FragCoord.z;
#endif
        FragColor = vec4(0.0, 1.0, 0.85, 1.0);
        return;
    }
#endif
    float d = GetDitherThreshold(gl_FragCoord.xy);
    vec4 c = vec4(0), nd = vec4(0), arm = vec4(0);
    float cutoff = 0.24 + 0.22 * GetDitherThreshold(gl_FragCoord.yx + vec2(17,31));
    bool faded = (fadeRange.x > 0.0 && d <= fadeRange.x) || d > fadeRange.y;
#ifdef RV_IMPOSTOR_FAST
    // Keep hardware depth testing on the card plane. Resolve coverage before
    // fetching the two material layers, especially on sparse foliage.
    vec3 coords[4];
    float levels[4];
    for (int i = 0; i < 4; ++i)
    {
        coords[i] = vec3(viewCoord[i].xy * 0.5 + 0.5, viewStep[i].w);
        levels[i] = textureQueryLod(colors,coords[i].xy).x;
        c += weights[i] * textureLod(colors,coords[i],levels[i]);
    }
    if (c.a < cutoff || faded) discard;
    for (int i = 0; i < 4; ++i)
    {
        nd += weights[i] * textureLod(normals,coords[i],levels[i]);
        arm += weights[i] * textureLod(materials,coords[i],levels[i]);
    }
    vec3 v_WorldPos = planePos;
#else
    float depthOffset = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        if (weights[i] <= 0.0) continue;
        vec3 q = viewCoord[i];
        vec4 slope = viewStep[i];
        vec3 uv = vec3(q.xy * 0.5 + 0.5, slope.w);
        // Use the unwarped footprint so leaf edges don't select blurry mip levels.
        vec2 dx = dFdx(uv.xy), dy = dFdy(uv.xy);
        vec4 color = textureGrad(colors,uv,dx,dy);
        if (color.a == 0.0) continue;
        vec4 normalDepth = textureGrad(normals,uv,dx,dy);
        if (parallax > 0.0 && color.a > 0.05)
        {
            float z = 1.0 - 2.0 * normalDepth.w / color.a;
            vec2 offset = slope.xy * (z - q.z) * smoothstep(0.05,0.6,color.a);
            vec3 warped = vec3(uv.xy + offset * parallax,uv.z);
            vec4 shifted = textureGrad(colors,warped,dx,dy);
            // Keep the original sample if the depth lookup moved into a hole.
            if (shifted.a >= color.a * 0.5)
            {
                color = shifted;
                normalDepth = textureGrad(normals,warped,dx,dy);
                uv = warped;
            }
        }
        float w = weights[i];
        c += w * color;
        nd += w * normalDepth;
        arm += w * textureGrad(materials,uv,dx,dy);
        depthOffset += w * ((1.0-q.z)*color.a - 2.0*normalDepth.w) * slope.z;
    }
    if (c.a < cutoff || faded) discard;
#ifdef RV_IMPOSTOR_PLANE
    vec3 v_WorldPos = planePos;
#else
    vec3 ray = planePos - camPos;
    float dz = dot(depthAxis, normalize(ray)) * clamp(depthOffset / c.a,-1.0,1.0);
    vec3 v_WorldPos = planePos + normalize(ray) * dz;
    vec4 clip = projection * view * vec4(v_WorldPos,1);
    gl_FragDepth = clip.z / clip.w * 0.5 + 0.5;
#endif
#endif
    // Empty texels are zero in every attachment. Undo coverage weighting after filtering.
    nd /= c.a;
    arm /= c.a;
    vec3 Nmap = normalize(normalBasis * (nd.xyz * 2.0 - 1.0));
    float roughness = clamp(arm.y,0.04,1.0);
    float metallic = arm.z;
#ifdef RV_OVERDRAW
    FragColor = vec4(1,0,0,0);
#elif !defined(RV_IMPOSTOR_LIT)
    gNormal = normalize(mat3(view) * Nmap);
    gRoughness = roughness;
    gMetallic = metallic;
    gEntityID = entity;
#else
    bool useToonShading = arm.w > 0.5;
    bool receiveShadows = shadowFlag != 0u;
    float matAO = arm.x;
    vec2 screenUV = gl_FragCoord.xy / windowSize;
    vec3 albedo = c.rgb / c.a;
    vec3 V = normalize(camPos - v_WorldPos);
    float viewDepth = abs(view[0][2] * v_WorldPos.x + view[1][2] * v_WorldPos.y + view[2][2] * v_WorldPos.z + view[3][2]);

    if (useToonShading)
    {
        float ssao = (!useSSAO) ? 1.0 : mix(1.0, texture(ssaoTexture, screenUV).r, 0.25);
        vec3 Lo = EvaluateDirectToonLighting(
            v_WorldPos, Nmap, V, albedo, roughness,
            toonShadeColor, toonThreshold, toonSmoothness, toonSpecularStrength,
            toonRimColor, toonRimStrength, viewDepth, receiveShadows,
            shadowMap, pointShadowMap, spotShadowMap
        );

        vec3 gi = useIBL
            ? (texture(irradianceMap, Nmap).rgb * iblIntensity * 0.35)
            : (ambientColor * ambientIntensity);
        vec3 toonAmbient = gi * mix(albedo * toonShadeColor, albedo, 0.5) * (matAO * ssao);
        FragColor = vec4(toonAmbient + Lo, 1.0);
        return;
    }

    float screenAO = useSSAO ? texture(ssaoTexture, screenUV).r : 1.0;
    float ao = matAO * screenAO;

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float extraDirShadow = (useContactShadows && receiveShadows) ? texture(contactShadowTexture, screenUV).r : 0.0;

    vec3 Lo = EvaluateDirectPBRLighting(
        v_WorldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
        viewDepth, receiveShadows, extraDirShadow,
        shadowMap, pointShadowMap, spotShadowMap
    );

    vec3 ambient = EvaluateAmbientIBL(
        v_WorldPos, Nmap, V, albedo, metallic, roughness, F0, 1.0,
        ao, useIBL, iblIntensity, ambientColor, ambientIntensity,
        irradianceMap, prefilterMap, brdfLUT
    );

    FragColor = vec4(ambient + Lo, 1.0);
#endif
}
