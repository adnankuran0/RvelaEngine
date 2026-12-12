#ifndef VERTEX_TBN_GLSL
#define VERTEX_TBN_GLSL

void ComputeVertexNT(mat3 normalMat, mat3 modelMat3, vec3 localNormal, vec3 localTangent, out vec3 outN, out vec3 outT)
{
    outN = normalize(normalMat * localNormal);
    vec3 rawT = modelMat3 * localTangent;
    rawT -= dot(rawT, outN) * outN;
    float tLen = length(rawT);
    outT = (tLen > 1e-5) ? (rawT / tLen) : vec3(0.0);
}

#endif
