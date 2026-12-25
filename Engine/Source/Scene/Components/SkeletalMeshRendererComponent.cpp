#include "rvelapch.h"
#include "Asset/Types/MeshAsset.h"
#include "Renderer/GPUResourceManager.h"
#include "SkeletalMeshRendererComponent.h"
#include "Renderer/Renderer.h"
#include "Renderer/ShaderManager.h"
#include <GLAD/gl.h>
#include <vector>

using namespace rv;

GPUMorphState::~GPUMorphState()
{
    if (weightsSSBO != 0)
    {
        glDeleteBuffers(1, &weightsSSBO);
        weightsSSBO = 0;
    }
    deformedMesh = nullptr;
}

void SkeletalMeshRendererComponent::RecreateFromMesh(Ref<SkeletalMeshAsset> mesh)
{
    morphState = nullptr;
    if (!mesh || !mesh->IsValid())
    {
        gpuMesh = nullptr;
        indexCount = 0;
        localAABB.Reset();
        return;
    }

    gpuMesh = Renderer::GetResourceManager().GetOrUploadSkeletalMesh(mesh);
    if (gpuMesh)
    {
        indexCount = gpuMesh->indexCount;
        localAABB = gpuMesh->localAABB;
    }
    else
    {
        indexCount = 0;
        localAABB.Reset();
    }
}

bool SkeletalMeshRendererComponent::UpdateBlendShapes(const Ref<SkeletalMeshAsset>& meshAsset, std::span<const float> weights, uint64_t version, bool hasAnyNonZero)
{
    if (!meshAsset || !meshAsset->HasBlendShapes() || !gpuMesh || gpuMesh->morphOffsetsSSBO == 0)
    {
        if (morphState)
            morphState->hasActiveMorph = false;
        return false;
    }

    const uint32_t vCount = meshAsset->GetVertexCount();
    const uint32_t shapeCount = meshAsset->GetBlendShapeCount();
    if (!hasAnyNonZero || weights.size() < shapeCount)
    {
        if (morphState)
        {
            morphState->hasActiveMorph = false;
            morphState->lastAppliedVersion = version;
        }
        return false;
    }

    if (morphState && morphState->hasActiveMorph && morphState->lastAppliedVersion == version)
    {
        return false;
    }

    if (vCount == 0 || shapeCount == 0)
    {
        if (morphState)
            morphState->hasActiveMorph = false;
        return false;
    }

    if (!morphState)
        morphState = std::make_shared<GPUMorphState>();

    if (!morphState->deformedMesh || morphState->allocatedVertexCount != vCount)
    {
        auto deformed = std::make_shared<GPUMesh>();
        auto vertices = meshAsset->GetVertices();
        auto indices = meshAsset->GetIndices();

        deformed->indexCount = static_cast<unsigned int>(indices.size());
        deformed->localAABB = meshAsset->GetAABB();
        deformed->lods = gpuMesh->lods;
        deformed->vertexCount = vCount;
        deformed->blendShapeCount = shapeCount;

        deformed->VAO.Init();
        deformed->VAO.Bind();

        deformed->VBO.Init(vertices.data(), vertices.size() * sizeof(SkeletalVertex));
        deformed->VBO.Bind();

        deformed->layout = BufferLayout();
        deformed->layout.BindVertexBuffer(deformed->VBO.getID());
        deformed->layout.Push<float>(3);
        deformed->layout.Push<float>(3);
        deformed->layout.Push<float>(3);
        deformed->layout.Push<float>(2);
        deformed->layout.Push<uint32_t>(4);
        deformed->layout.Push<float>(4);
        deformed->VAO.SetBufferLayout(deformed->layout);

        deformed->EBO.Init(indices.data(), indices.size() * sizeof(unsigned int));
        deformed->EBO.Bind();
        deformed->VAO.Unbind();

        morphState->deformedMesh = std::move(deformed);
        morphState->allocatedVertexCount = vCount;
    }

    if (morphState->weightsSSBO == 0 || morphState->allocatedShapeCount != shapeCount)
    {
        if (morphState->weightsSSBO != 0)
            glDeleteBuffers(1, &morphState->weightsSSBO);
        glGenBuffers(1, &morphState->weightsSSBO);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, morphState->weightsSSBO);
        glBufferData(GL_SHADER_STORAGE_BUFFER, shapeCount * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        morphState->allocatedShapeCount = shapeCount;
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, morphState->weightsSSBO);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, shapeCount * sizeof(float), weights.data());

    Shader& morphShader = ShaderManager::Get("BlendShapeMorph");
    if (morphShader.ID == 0)
    {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        morphState->hasActiveMorph = false;
        return false;
    }

    morphShader.use();
    morphShader.setUInt("u_VertexCount", vCount);
    morphShader.setUInt("u_BlendShapeCount", shapeCount);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, gpuMesh->VBO.getID());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, morphState->deformedMesh->VBO.getID());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, gpuMesh->morphOffsetsSSBO);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, gpuMesh->morphDeltasSSBO);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, morphState->weightsSSBO);

    const unsigned int groups = (vCount + 63u) / 64u;
    morphShader.dispatch(groups, 1, 1);

    morphState->lastAppliedVersion = version;
    morphState->hasActiveMorph = true;
    return true;
}

json SkeletalMeshRendererComponent::Serialize() const
{
    json j;
    j["castShadows"] = castShadow;
    return j;
}

void SkeletalMeshRendererComponent::Deserialize(const json& j)
{
    if (j.contains("castShadows"))
        castShadow = j["castShadows"].get<bool>();
    else if (j.contains("castShadow"))
        castShadow = j["castShadow"].get<bool>();
}
