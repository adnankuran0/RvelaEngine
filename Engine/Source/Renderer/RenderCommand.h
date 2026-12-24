#pragma once
#include "Core/Ref.h"
#include "Core/GraphicsTypes.h"
#include "Math/AABB.h"
#include "Asset/Types/TerrainAsset.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUMaterial.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>

namespace rv {

struct TransformComponent;
struct TerrainComponent;

inline uint64_t BuildRenderSortKey(uint32_t shaderId, uint32_t materialId, uint32_t meshId, uint16_t depthQuantized) noexcept
{
    uint64_t key = 0;
    key |= (static_cast<uint64_t>(shaderId & 0xFFFFu) << 48);
    key |= (static_cast<uint64_t>(materialId & 0xFFFFu) << 32);
    key |= (static_cast<uint64_t>(meshId & 0xFFFFu) << 16);
    key |= static_cast<uint64_t>(depthQuantized);
    return key;
}

struct TerrainRenderCommand
{
    uint32_t entityId = 0;
    glm::mat4 worldMatrix{ 1.0f };
    const TransformComponent* transform = nullptr;
    const TerrainComponent* terrain = nullptr;
    Ref<TerrainAsset> asset = nullptr;
    AABB worldAABB;
    float distanceToCamera = 0.0f;
    float lodScale = 1.0f;
    bool castShadows = true;
    bool enableGrass = true;
    bool enableTrees = true;
    mutable uint32_t lastDrawnPatchCount = 0;
};

struct DecalRenderCommand
{
    uint32_t entityId = 0;
    glm::mat4 worldMatrix{ 1.0f };
    glm::mat4 invWorldMatrix{ 1.0f };
    glm::vec4 color{ 1.0f };
    GLuint textureID = 0;
    bool hasTexture = false;
    GLuint normalTextureID = 0;
    bool hasNormalMap = false;
    float normalStrength = 1.0f;
    GLuint roughnessTextureID = 0;
    bool hasRoughnessMap = false;
    float roughness = 1.0f;
    float metallic = 0.0f;
    unsigned int samplerID = 0;
    float opacity = 1.0f;
    float angleCutoff = 0.5f;
    bool lit = true;
    bool receiveShadows = true;
    float upperFade = 0.25f;
    float lowerFade = 0.25f;
    bool distanceFade = false;
    float fadeStart = 30.0f;
    float fadeEnd = 50.0f;
    int renderOrder = 0;
    float distanceToCamera = 0.0f;
    AABB worldAABB;
};

struct ParticleRenderCommand
{
    std::shared_ptr<GPUMesh> mesh;
    std::shared_ptr<GPUMaterial> material;
    uint32_t instanceOffset = 0;
    uint32_t instanceCount = 0;
    bool localCoords = false;
    glm::vec3 worldPosition{ 0.0f };
    float distanceToCamera = 0.0f;
    int indexCount = 0;
};

struct SkeletalRenderCommand
{
    uint32_t entityId = 0;
    glm::mat4 worldMatrix{ 1.0f };
    glm::mat3 normalMatrix{ 1.0f };
    AABB worldAABB;
    std::shared_ptr<GPUMesh> mesh;
    std::shared_ptr<GPUMaterial> material;
    const glm::mat4* boneMatrices = nullptr;
    uint32_t boneCount = 0;
    uint32_t skeletonSortId = 0;
    float distanceToCamera = 0.0f;
    float visibilityFade = 1.0f;
    uint64_t sortKey = 0;
};

struct RenderCommand
{
    uint32_t entityId = 0;
    glm::mat4 worldMatrix{ 1.0f };
    glm::mat3 normalMatrix{ 1.0f };
    AABB worldAABB;
    std::shared_ptr<GPUMesh> mesh;
    std::shared_ptr<GPUMaterial> material;
    float distanceToCamera = 0.0f;
    float visibilityFade = 1.0f;
    uint32_t lodIndex = 0;
    float impostorDistance = 0.0f;
    int impostorQuality = 0;
    bool impostorParallax = false;
    bool impostorPixelDepth = false;
    uint32_t indexCount = 0;
    uint32_t indexOffset = 0;
    uint64_t sortKey = 0;

    bool CanBatchWith(const RenderCommand& other) const noexcept
    {
        return mesh == other.mesh &&
               material == other.material &&
               indexOffset == other.indexOffset &&
               indexCount == other.indexCount;
    }
};

}
