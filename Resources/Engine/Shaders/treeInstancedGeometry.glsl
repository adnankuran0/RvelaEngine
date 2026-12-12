#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTangent;
layout(location = 3) in vec2 aTexCoords;

#include "Common/Camera.glsl"
#include "Common/TreeCommon.glsl"
#include "Common/VertexTBN.glsl"

uniform uint u_InstanceOffset;
uniform vec2 UVScale;
uniform vec2 UVOffset;

out vec3 v_WorldPos;
out vec3 v_WorldNormal;
out vec3 v_WorldTangent;
out vec2 v_UV;
out float v_Fade;

void main()
{
    TreeInstanceGPU inst = b_TreeInstances[u_InstanceOffset + uint(gl_InstanceID)];
    mat4 model = inst.model;
    v_Fade = inst.fadePad.x;

    vec4 worldPos = model * vec4(aPos, 1.0);
    mat3 m3 = mat3(model);
    vec3 N, T;
    ComputeVertexNT(transpose(inverse(m3)), m3, aNormal, aTangent, N, T);

    v_WorldPos = worldPos.xyz;
    v_WorldNormal = N;
    v_WorldTangent = T;
    v_UV = aTexCoords * UVScale + UVOffset;

    gl_Position = projection * view * worldPos;
}

#shader fragment
#version 460 core

#include "Common/Camera.glsl"
#include "Common/Dither.glsl"
#include "Common/NormalMapping.glsl"

in vec3 v_WorldPos;
in vec3 v_WorldNormal;
in vec3 v_WorldTangent;
in vec2 v_UV;
in float v_Fade;

layout(location = 0) out vec3 gNormal;
layout(location = 1) out float gRoughness;
layout(location = 2) out float gMetallic;
layout(location = 3) out uint gEntityID;

layout(binding = 0) uniform sampler2D albedoMap;
layout(binding = 1) uniform sampler2D roughnessMap;
layout(binding = 2) uniform sampler2D metallicMap;
layout(binding = 3) uniform sampler2D normalMap;

uniform bool useAlbedoMap;
uniform bool useRoughnessMap;
uniform bool useMetallicMap;
uniform bool useNormalMap;
uniform float normalScale;
uniform vec4 albedoColor;
uniform float roughness;
uniform float metallic;
uniform int transparencyMode;
uniform float alphaCutoff;
uniform uint u_EntityID;

void main()
{
    if (v_Fade < 0.999 && GetDitherThreshold(gl_FragCoord.xy) > v_Fade)
        discard;

    if (transparencyMode > 0)
    {
        float a = (useAlbedoMap ? texture(albedoMap, v_UV).a : 1.0) * albedoColor.a;
        if (a < alphaCutoff)
            discard;
    }

    mat3 TBN = BuildFastTBN(v_WorldNormal, v_WorldTangent, true);
    vec3 worldNmap = useNormalMap
        ? normalize(TBN * UnpackNormalRG(texture(normalMap, v_UV).rg, normalScale))
        : TBN[2];

    gNormal = normalize(mat3(view) * worldNmap);
    gRoughness = clamp(useRoughnessMap ? texture(roughnessMap, v_UV).r : roughness, 0.04, 1.0);
    gMetallic = clamp(useMetallicMap ? texture(metallicMap, v_UV).r : metallic, 0.0, 1.0);
    gEntityID = u_EntityID;
}
