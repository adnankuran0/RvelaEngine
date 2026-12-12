#ifndef INSTANCE_DATA_GLSL
#define INSTANCE_DATA_GLSL

struct GPUInstanceData
{
    mat4 model;
    mat4 normalMat4;
    uint entityId;
    float visibilityFade;
    float padding0;
    float padding1;
};

layout(std430, binding = 7) readonly buffer InstanceBatchSSBO
{
    GPUInstanceData u_Instances[];
};

uniform int u_UseInstancing = 0;
uniform int u_InstanceOffset = 0;

#define GetInstanceIndex() (u_InstanceOffset + gl_InstanceID)

#endif
