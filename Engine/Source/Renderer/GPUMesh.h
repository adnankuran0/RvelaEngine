#pragma once
#include "VertexArray.h"
#include "VertexBuffer.h"
#include "ElementBuffer.h"
#include "BufferLayout.h"
#include "Math/AABB.h"
#include <cstdint>
#include <utility>
#include <vector>

namespace rv {

struct GPUMorphDelta
{
    uint32_t shapeIndex = 0;
    float dx = 0.0f;
    float dy = 0.0f;
    float dz = 0.0f;
    float nx = 0.0f;
    float ny = 0.0f;
    float nz = 0.0f;
    uint32_t pad = 0;
};
static_assert(sizeof(GPUMorphDelta) == 32, "GPUMorphDelta must be 32 bytes for std430");

struct GPULOD
{
    unsigned int indexOffset = 0;
    unsigned int indexCount = 0;
    float screenRatio = 0.0f;
    float lodError = 0.0f;
};

struct GPUMesh
{
    VertexArray VAO;
    VertexBuffer VBO;
    ElementBuffer EBO;
    BufferLayout layout;
    unsigned int indexCount = 0;
    AABB localAABB;
    std::vector<GPULOD> lods;

    unsigned int morphOffsetsSSBO = 0;
    unsigned int morphDeltasSSBO = 0;
    unsigned int vertexCount = 0;
    unsigned int blendShapeCount = 0;

    GPUMesh() = default;
    GPUMesh(const GPUMesh&) = delete;
    GPUMesh& operator=(const GPUMesh&) = delete;
    GPUMesh(GPUMesh&& other) noexcept
        : VAO(std::move(other.VAO))
        , VBO(std::move(other.VBO))
        , EBO(std::move(other.EBO))
        , layout(std::move(other.layout))
        , indexCount(other.indexCount)
        , localAABB(other.localAABB)
        , lods(std::move(other.lods))
        , morphOffsetsSSBO(std::exchange(other.morphOffsetsSSBO, 0u))
        , morphDeltasSSBO(std::exchange(other.morphDeltasSSBO, 0u))
        , vertexCount(other.vertexCount)
        , blendShapeCount(other.blendShapeCount)
    {
    }
    GPUMesh& operator=(GPUMesh&& other) noexcept
    {
        if (this != &other)
        {
            ReleaseMorphBuffers();
            VAO = std::move(other.VAO);
            VBO = std::move(other.VBO);
            EBO = std::move(other.EBO);
            layout = std::move(other.layout);
            indexCount = other.indexCount;
            localAABB = other.localAABB;
            lods = std::move(other.lods);
            morphOffsetsSSBO = std::exchange(other.morphOffsetsSSBO, 0u);
            morphDeltasSSBO = std::exchange(other.morphDeltasSSBO, 0u);
            vertexCount = other.vertexCount;
            blendShapeCount = other.blendShapeCount;
        }
        return *this;
    }
    ~GPUMesh();

    void ReleaseMorphBuffers();

    inline void Bind() const noexcept
    {
        VAO.Bind();
    }
};

}
