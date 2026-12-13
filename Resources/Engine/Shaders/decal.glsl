#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;

#include "Common/Camera.glsl"

struct DecalInstance
{
    mat4 model;
    mat4 invModel;
    vec4 color;
    vec4 params0; // x: opacity, y: angleCutoff, z: upperFade, w: lowerFade
    vec4 params1; // x: fadeStart, y: fadeEnd, z: roughness, w: metallic
    vec4 params2; // x: normalStrength, y: hasNormalMap, z: hasRoughnessMap, w: 0
    vec4 flags;   // x: hasTexture, y: lit, z: receiveShadows, w: distanceFade
};

layout(std430, binding = 10) readonly buffer DecalInstanceBuffer
{
    DecalInstance decals[];
};

uniform int u_BaseInstance;

flat out int v_InstanceIdx;

void main()
{
    int idx = u_BaseInstance + gl_InstanceID;
    v_InstanceIdx = idx;
    gl_Position = projection * view * decals[idx].model * vec4(aPos, 1.0);
}

#shader fragment
#version 460 core

layout(location = 0) out vec4 FragColor;

#include "Common/Camera.glsl"
#include "Common/Constants.glsl"
#include "Common/Depth.glsl"
#include "Common/Lights.glsl"
#include "Common/Lighting.glsl"

struct DecalInstance
{
    mat4 model;
    mat4 invModel;
    vec4 color;
    vec4 params0;
    vec4 params1;
    vec4 params2;
    vec4 flags;
};

layout(std430, binding = 10) readonly buffer DecalInstanceBuffer
{
    DecalInstance decals[];
};

flat in int v_InstanceIdx;

layout(binding = 0) uniform sampler2D u_DepthTexture;
layout(binding = 1) uniform sampler2D u_NormalTexture;
layout(binding = 2) uniform sampler2D u_DecalTexture;
layout(binding = 3) uniform sampler2D u_NormalMap;
layout(binding = 4) uniform sampler2D u_RoughnessMap;

layout(binding = 6) uniform sampler2DArray shadowMap;
layout(binding = 7) uniform samplerCubeArray pointShadowMap;
layout(binding = 8) uniform samplerCube irradianceMap;
layout(binding = 9) uniform samplerCube prefilterMap;
layout(binding = 10) uniform sampler2D brdfLUT;
layout(binding = 11) uniform sampler2DArray spotShadowMap;

uniform vec3 ambientColor;
uniform float ambientIntensity;
uniform bool useIBL;
uniform float iblIntensity;

void main()
{
    DecalInstance inst = decals[v_InstanceIdx];
    mat4 u_Model = inst.model;
    mat4 u_InvModel = inst.invModel;
    vec4 u_Color = inst.color;
    float u_Opacity = inst.params0.x;
    float u_AngleCutoff = inst.params0.y;
    float u_UpperFade = inst.params0.z;
    float u_LowerFade = inst.params0.w;
    float u_FadeStart = inst.params1.x;
    float u_FadeEnd = inst.params1.y;
    float u_Roughness = inst.params1.z;
    float u_Metallic = inst.params1.w;
    float u_NormalStrength = inst.params2.x;
    bool u_HasNormalMap = inst.params2.y > 0.5;
    bool u_HasRoughnessMap = inst.params2.z > 0.5;
    bool u_HasTexture = inst.flags.x > 0.5;
    bool u_Lit = inst.flags.y > 0.5;
    bool u_ReceiveShadows = inst.flags.z > 0.5;
    bool u_DistanceFade = inst.flags.w > 0.5;

    vec2 screenUV = gl_FragCoord.xy / windowSize;

    float depth = texture(u_DepthTexture, screenUV).r;
    if (depth >= 0.999999)
        discard;

    vec3 viewPos = ReconstructViewPos(screenUV, depth, invProjection);
    vec3 worldPos = (invView * vec4(viewPos, 1.0)).xyz;

    vec3 localPos = (u_InvModel * vec4(worldPos, 1.0)).xyz;
    if (any(greaterThan(abs(localPos), vec3(0.5))))
        discard;

    float fadeAlpha = u_Opacity * u_Color.a;
    if (u_UpperFade > 0.001)
    {
        float upperStart = 0.5 - clamp(u_UpperFade, 0.0, 0.5);
        fadeAlpha *= smoothstep(0.5, upperStart, localPos.z);
    }
    if (u_LowerFade > 0.001)
    {
        float lowerStart = -0.5 + clamp(u_LowerFade, 0.0, 0.5);
        fadeAlpha *= smoothstep(-0.5, lowerStart, localPos.z);
    }
    if (u_DistanceFade && u_FadeEnd > u_FadeStart)
    {
        float camDist = length(worldPos - camPos);
        fadeAlpha *= smoothstep(u_FadeEnd, u_FadeStart, camDist);
    }
    if (fadeAlpha <= 0.001)
        discard;

    vec3 worldNormal = vec3(0.0, 1.0, 0.0);
    if (u_Lit || u_AngleCutoff > 0.0)
    {
        vec3 viewNormal = texture(u_NormalTexture, screenUV).rgb;
        if (dot(viewNormal, viewNormal) > 0.0001)
        {
            vec3 normVN = normalize(viewNormal);
            worldNormal = normalize(mat3(invView) * normVN);

            if (u_AngleCutoff > 0.0)
            {
                vec3 decalForwardView = normalize(mat3(view) * (-u_Model[2].xyz));
                float NdotD = dot(normVN, -decalForwardView);
                float minCos = cos(radians(u_AngleCutoff));
                fadeAlpha *= smoothstep(minCos * 0.7, minCos, NdotD);
                if (fadeAlpha <= 0.001)
                    discard;
            }
        }
    }

    vec2 decalUV = localPos.xy + 0.5;
    vec4 texColor = u_HasTexture ? texture(u_DecalTexture, decalUV) : vec4(1.0);
    vec4 finalColor = vec4(texColor.rgb * u_Color.rgb, texColor.a * fadeAlpha);

    if (finalColor.a <= 0.001)
        discard;

    if (u_Lit)
    {
        vec3 albedo = finalColor.rgb;
        vec3 N = worldNormal;

        if (u_HasNormalMap)
        {
            vec3 tangentCandidate = u_Model[0].xyz;
            float tLen2 = dot(tangentCandidate, tangentCandidate);
            vec3 T = (tLen2 > 1e-8) ? (tangentCandidate * inversesqrt(tLen2)) : vec3(1.0, 0.0, 0.0);
            T = T - dot(T, N) * N;
            if (dot(T, T) < 1e-6)
            {
                vec3 fallbackUp = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
                T = cross(fallbackUp, N);
            }
            T = normalize(T);
            vec3 B = cross(N, T);
            if (dot(B, u_Model[1].xyz) < 0.0)
                B = -B;

            vec3 mapN = texture(u_NormalMap, decalUV).xyz * 2.0 - 1.0;
            mapN.xy *= u_NormalStrength;
            mapN = normalize(mapN);
            N = normalize(T * mapN.x + B * mapN.y + N * mapN.z);
        }

        float roughness = clamp(
            u_HasRoughnessMap ? (texture(u_RoughnessMap, decalUV).r * u_Roughness) : u_Roughness,
            0.04, 1.0
        );
        float metallic = clamp(u_Metallic, 0.0, 1.0);
        vec3 V = normalize(camPos - worldPos);
        vec3 F0 = mix(vec3(0.04), albedo, metallic);
        float viewDepth = abs(viewPos.z);

        vec3 Lo = EvaluateDirectPBRLighting(
            worldPos, N, V, albedo, metallic, roughness, F0, 1.0, viewDepth,
            u_ReceiveShadows, 0.0, shadowMap, pointShadowMap, spotShadowMap
        );

        vec3 ambient = EvaluateAmbientIBL(
            worldPos, N, V, albedo, metallic, roughness, F0, 1.0, 1.0,
            useIBL, iblIntensity, ambientColor, ambientIntensity,
            irradianceMap, prefilterMap, brdfLUT
        );

        finalColor.rgb = ambient + Lo;
    }

    FragColor = finalColor;
}
