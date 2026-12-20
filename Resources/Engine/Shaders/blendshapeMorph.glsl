#shader compute
#version 460 core

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

struct GPUMorphDelta
{
    uint shapeIndex;
    float dx;
    float dy;
    float dz;
    float nx;
    float ny;
    float nz;
    uint pad;
};

layout(std430, binding = 0) readonly buffer BaseVertices
{
    uint baseData[];
};

layout(std430, binding = 1) writeonly buffer DeformedVertices
{
    uint outData[];
};

layout(std430, binding = 2) readonly buffer MorphOffsets
{
    uint vertexDeltaOffsets[];
};

layout(std430, binding = 3) readonly buffer MorphDeltas
{
    GPUMorphDelta deltas[];
};

layout(std430, binding = 4) readonly buffer MorphWeights
{
    float weights[];
};

uniform uint u_VertexCount;
uniform uint u_BlendShapeCount;

void main()
{
    uint v = gl_GlobalInvocationID.x;
    if (v >= u_VertexCount)
        return;

    uint base = v * 19u;
    for (uint i = 0u; i < 19u; ++i)
    {
        outData[base + i] = baseData[base + i];
    }

    uint start = vertexDeltaOffsets[v];
    uint end = vertexDeltaOffsets[v + 1u];
    if (start < end)
    {
        vec3 pos = vec3(
            uintBitsToFloat(baseData[base + 0u]),
            uintBitsToFloat(baseData[base + 1u]),
            uintBitsToFloat(baseData[base + 2u])
        );
        vec3 nrm = vec3(
            uintBitsToFloat(baseData[base + 3u]),
            uintBitsToFloat(baseData[base + 4u]),
            uintBitsToFloat(baseData[base + 5u])
        );

        for (uint k = start; k < end; ++k)
        {
            uint s = deltas[k].shapeIndex;
            if (s < u_BlendShapeCount)
            {
                float w = weights[s];
                if (w != 0.0)
                {
                    pos += vec3(deltas[k].dx, deltas[k].dy, deltas[k].dz) * w;
                    nrm += vec3(deltas[k].nx, deltas[k].ny, deltas[k].nz) * w;
                }
            }
        }

        float nLen = length(nrm);
        if (nLen > 1e-6)
            nrm /= nLen;

        outData[base + 0u] = floatBitsToUint(pos.x);
        outData[base + 1u] = floatBitsToUint(pos.y);
        outData[base + 2u] = floatBitsToUint(pos.z);
        outData[base + 3u] = floatBitsToUint(nrm.x);
        outData[base + 4u] = floatBitsToUint(nrm.y);
        outData[base + 5u] = floatBitsToUint(nrm.z);
    }
}
