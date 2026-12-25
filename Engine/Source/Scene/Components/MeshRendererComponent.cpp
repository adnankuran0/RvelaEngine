#include "rvelapch.h"
#include "Renderer/GPUResourceManager.h"
#include "MeshRendererComponent.h"
#include "Renderer/Renderer.h"

using namespace rv;

void MeshRendererComponent::RecreateFromMesh(Ref<MeshAsset> mesh)
{
    if (!mesh || !mesh->IsValid())
    {
        gpuMesh = nullptr;
        indexCount = 0;
        localAABB.Reset();
        currentLOD = 0;
        return;
    }

    gpuMesh = Renderer::GetResourceManager().GetOrUploadMesh(mesh);
    if (gpuMesh)
    {
        indexCount = !gpuMesh->lods.empty() ? gpuMesh->lods[0].indexCount : gpuMesh->indexCount;
        localAABB = gpuMesh->localAABB;
        currentLOD = 0;
    }
    else
    {
        indexCount = 0;
        localAABB.Reset();
        currentLOD = 0;
    }
}

json MeshRendererComponent::Serialize() const
{
    json j;
    j["castShadows"] = castShadow;
    j["enableAutoLOD"] = enableAutoLOD;
    j["impostorDistance"] = impostorDistance;
    j["impostorQuality"] = impostorQuality;
    j["impostorParallax"] = impostorParallax;
    j["impostorPixelDepth"] = impostorPixelDepth;
    j["lodBias"] = lodBias;
    return j;
}

void MeshRendererComponent::Deserialize(const json& j)
{
    if (j.contains("castShadows"))
        castShadow = j["castShadows"].get<bool>();
    else if (j.contains("castShadow"))
        castShadow = j["castShadow"].get<bool>();

    impostorDistance = glm::clamp(j.value("impostorDistance", 0.0f), 0.0f, 2500.0f);
    impostorQuality = glm::clamp(j.value("impostorQuality", 0), 0, 3);
    impostorParallax = j.value("impostorParallax", false);
    impostorPixelDepth = j.value("impostorPixelDepth", false);
    if (j.contains("enableAutoLOD"))
        enableAutoLOD = j["enableAutoLOD"].get<bool>();
    if (j.contains("lodBias"))
        lodBias = j["lodBias"].get<float>();
}
