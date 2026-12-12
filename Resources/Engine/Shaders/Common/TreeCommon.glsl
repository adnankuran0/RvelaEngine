#ifndef TREE_COMMON_GLSL
#define TREE_COMMON_GLSL

struct TreeInstanceGPU
{
    mat4 model;
    vec4 fadePad; // x = fade
};

layout(std430, binding = 4) readonly buffer TreeInstanceBuffer
{
    TreeInstanceGPU b_TreeInstances[];
};

#endif
