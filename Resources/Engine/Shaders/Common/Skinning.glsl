#ifndef SKINNING_GLSL
#define SKINNING_GLSL

#ifdef SKELETAL
layout(location = 4) in uvec4 aBoneIDs;
layout(location = 5) in vec4 aWeights;

const int MAX_BONES = 200;
uniform mat4 u_BoneMatrices[MAX_BONES];

mat4 ComputeSkinMatrix()
{
    mat4 skinMatrix = mat4(0.0);
    float totalWeight = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        float w = aWeights[i];
        if (w <= 0.0) continue;
        uint id = aBoneIDs[i];
        if (id < uint(MAX_BONES))
        {
            skinMatrix += u_BoneMatrices[id] * w;
            totalWeight += w;
        }
    }
    return (totalWeight <= 0.0001) ? mat4(1.0) : skinMatrix;
}
#endif

#endif
