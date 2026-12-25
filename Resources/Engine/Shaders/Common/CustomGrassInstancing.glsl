#ifndef CUSTOM_GRASS_INSTANCING_GLSL
#define CUSTOM_GRASS_INSTANCING_GLSL

#ifdef GRASS_INSTANCED
struct GrassInstanceGPU
{
    vec4 posScaleY;
    vec4 rotScaleXZFade;
    vec4 terrainNormalPad;
};

layout(std430, binding = 4) readonly buffer GrassInstanceBuffer
{
    GrassInstanceGPU b_Instances[];
};

uniform mat4 u_GrassPartTransform;
uniform mat3 u_GrassPartNormal;
uniform bool u_AlignToNormal;
uniform float u_MeshHeight;
uniform float u_TiltRandomness;

void BuildCustomGrassMatrices(
    GrassInstanceGPU grassInst,
    out mat4 outModel,
    out mat3 outNormalMatrix,
    out float outFade)
{
    vec3 gBasePos = grassInst.posScaleY.xyz;
    float gScaleY = max(grassInst.posScaleY.w, 1e-4);
    float gYaw = grassInst.rotScaleXZFade.x;
    float gScaleXZ = max(grassInst.rotScaleXZFade.y, 1e-4);
    outFade = grassInst.rotScaleXZFade.z;
    float gPhase = grassInst.rotScaleXZFade.w;
    vec3 gTerrainN = normalize(grassInst.terrainNormalPad.xyz);

    float gCy = cos(gYaw);
    float gSy = sin(gYaw);
    mat3 gRotY = mat3(
        vec3( gCy, 0.0, gSy),
        vec3( 0.0, 1.0, 0.0),
        vec3(-gSy, 0.0, gCy)
    );

    mat3 gAlignMat = mat3(1.0);
    if (u_AlignToNormal)
    {
        vec3 gUp = gTerrainN;
        vec3 gRefAxis = abs(gUp.z) < 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec3 gRight = normalize(cross(gRefAxis, gUp));
        vec3 gFwd = cross(gUp, gRight);
        gAlignMat = mat3(gRight, gUp, gFwd);
    }

    float gTiltX = sin(gPhase * 1.73) * (u_TiltRandomness * 0.45);
    float gTiltZ = cos(gPhase * 2.19) * (u_TiltRandomness * 0.45);
    float gCx = cos(gTiltX), gSx = sin(gTiltX);
    float gCz = cos(gTiltZ), gSz = sin(gTiltZ);
    mat3 gTiltXMat = mat3(
        vec3(1.0,  0.0, 0.0),
        vec3(0.0,  gCx, gSx),
        vec3(0.0, -gSx, gCx)
    );
    mat3 gTiltZMat = mat3(
        vec3( gCz, gSz, 0.0),
        vec3(-gSz, gCz, 0.0),
        vec3( 0.0, 0.0, 1.0)
    );

    mat3 gRot = gAlignMat * gRotY * gTiltZMat * gTiltXMat;
    mat3 gRS = mat3(
        gRot[0] * gScaleXZ,
        gRot[1] * gScaleY,
        gRot[2] * gScaleXZ
    );

    outModel = mat4(
        vec4(gRS[0], 0.0),
        vec4(gRS[1], 0.0),
        vec4(gRS[2], 0.0),
        vec4(gBasePos, 1.0)
    );

    float invScaleXZ = 1.0 / gScaleXZ;
    float invScaleY = 1.0 / gScaleY;
    outNormalMatrix = mat3(
        gRot[0] * invScaleXZ,
        gRot[1] * invScaleY,
        gRot[2] * invScaleXZ
    );
    outModel *= u_GrassPartTransform;
    outNormalMatrix *= u_GrassPartNormal;
}
#endif

#endif
