#pragma once
#include "Renderer/GPUMesh.h"
#include "Math/AABB.h"
#include "Asset/Types/SkeletalMeshAsset.h"
#include "Core/Ref.h"
#include <cstdint>
#include <memory>
#include <span>
#include <nlohmann/json.hpp>

namespace rv {

using json = nlohmann::json;

struct GPUMorphState
{
    std::shared_ptr<GPUMesh> deformedMesh = nullptr;
    unsigned int weightsSSBO = 0;
    uint32_t allocatedVertexCount = 0;
    uint32_t allocatedShapeCount = 0;
    uint64_t lastAppliedVersion = 0;
    bool hasActiveMorph = false;

    GPUMorphState() = default;
    GPUMorphState(const GPUMorphState&) = delete;
    GPUMorphState& operator=(const GPUMorphState&) = delete;
    ~GPUMorphState();
};

struct alignas(16) SkeletalMeshRendererComponent
{
public:
    AABB localAABB;
    AABB worldAABB;
    unsigned int indexCount = 0;
    std::shared_ptr<GPUMesh> gpuMesh = nullptr;
    std::shared_ptr<GPUMorphState> morphState = nullptr;

    SkeletalMeshRendererComponent() = default;
    SkeletalMeshRendererComponent(const SkeletalMeshRendererComponent& other)
        : localAABB(other.localAABB)
        , worldAABB(other.worldAABB)
        , indexCount(other.indexCount)
        , gpuMesh(other.gpuMesh)
        , morphState(nullptr)
        , castShadow(other.castShadow)
    {
    }
    SkeletalMeshRendererComponent& operator=(const SkeletalMeshRendererComponent& other)
    {
        if (this != &other)
        {
            localAABB = other.localAABB;
            worldAABB = other.worldAABB;
            indexCount = other.indexCount;
            gpuMesh = other.gpuMesh;
            morphState = nullptr;
            castShadow = other.castShadow;
        }
        return *this;
    }
    SkeletalMeshRendererComponent(SkeletalMeshRendererComponent&&) = default;
    SkeletalMeshRendererComponent& operator=(SkeletalMeshRendererComponent&&) = default;

    SkeletalMeshRendererComponent(Ref<SkeletalMeshAsset> mesh)
    {
        if (mesh)
            RecreateFromMesh(mesh);
    }

    void RecreateFromMesh(Ref<SkeletalMeshAsset> mesh);
    bool UpdateBlendShapes(const Ref<SkeletalMeshAsset>& meshAsset, std::span<const float> weights, uint64_t version, bool hasAnyNonZero);

    inline std::shared_ptr<GPUMesh> GetActiveGPUMesh() const noexcept
    {
        if (morphState && morphState->hasActiveMorph && morphState->deformedMesh)
            return morphState->deformedMesh;
        return gpuMesh;
    }

    inline void Destroy() noexcept
    {
        morphState = nullptr;
        gpuMesh = nullptr;
        indexCount = 0;
    }

    inline void Bind() const noexcept
    {
        auto active = GetActiveGPUMesh();
        if (active && active->VAO.getID() != 0)
            active->Bind();
    }

    inline bool IsCastShadow() const noexcept { return castShadow; }
    inline void SetCastShadow(bool isCastsShadow) noexcept { castShadow = isCastsShadow; }

    json Serialize() const;
    void Deserialize(const json& j);

private:
    bool castShadow = true;
};

}
