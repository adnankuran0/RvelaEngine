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
    vec4 params1; // x: fadeStart, y: fadeEnd, z: 0, w: 0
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
#include "Common/PBR.glsl"
#include "Common/Shadows.glsl"

struct DecalInstance
{
    mat4 model;
    mat4 invModel;
    vec4 color;
    vec4 params0;
    vec4 params1;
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

layout(binding = 6) uniform sampler2DArray shadowMap;
layout(binding = 7) uniform samplerCubeArray pointShadowMap;
layout(binding = 8) uniform samplerCube irradianceMap;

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
        vec3 Lo = vec3(0.0);
        vec3 albedo = finalColor.rgb;
        vec3 albedoOverPI = albedo * INV_PI;
        float viewDepth = abs(viewPos.z);

        if (hasDirectionalLight == 1)
        {
            vec3 L = normalize(-directionalLight.direction.xyz);
            float NdotL = max(dot(worldNormal, L), 0.0);
            if (NdotL > 0.0)
            {
                bool castShadows = directionalLight.direction.w > 0.5;
                float shadow = (castShadows && u_ReceiveShadows)
                    ? calculateDirectionalShadow(shadowMap, worldPos, worldNormal, L, viewDepth, directionalLight.shadowBias, directionalLight.normalBias, directionalLight.blurRadius)
                    : 0.0;

                vec3 radiance = directionalLight.colorIntensity.rgb * directionalLight.colorIntensity.a;
                Lo += (1.0 - shadow) * albedoOverPI * radiance * NdotL;
            }
        }

        int numPoints = min(pointLightCount, MAX_POINT_LIGHTS);
        for (int i = 0; i < numPoints; ++i)
        {
            PointLight light = pointLights[i];
            vec3 L_vec = light.position.xyz - worldPos;
            float dist2 = dot(L_vec, L_vec);
            float radius2 = light.radius * light.radius;
            if (dist2 > radius2) continue;

            vec3 L = L_vec * inversesqrt(max(dist2, 1e-8));
            float NdotL = max(dot(worldNormal, L), 0.0);
            if (NdotL <= 0.0) continue;

            float attenuation = ComputeWindowedAttenuation(dist2, light.radius);
            float shadow = (light.shadowIndex >= 0 && u_ReceiveShadows)
                ? calculatePointLightShadow(pointShadowMap, light.shadowIndex, worldPos, light.position.xyz, light.radius, worldNormal, light.shadowBias, light.blurRadius)
                : 0.0;

            vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * attenuation;
            Lo += (1.0 - shadow) * albedoOverPI * radiance * NdotL;
        }

        vec3 ambient = useIBL
            ? (texture(irradianceMap, worldNormal).rgb * albedo * iblIntensity)
            : (ambientColor * ambientIntensity * albedo);

        finalColor.rgb = ambient + Lo;
    }

    FragColor = finalColor;
}
