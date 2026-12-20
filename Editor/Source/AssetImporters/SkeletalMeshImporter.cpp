#include "editorpch.h"
#include "rvelapch.h"
#include "SkeletalMeshImporter.h"
#include "Asset/CacheTypes/SkeletalMeshCacheHeader.h"
#include "Asset/AssetMeta.h"
#include "Asset/AssetRegistry.h"
#include "Asset/AssetManager.h"
#include "Math/AABB.h"
#include "Core/Log.h"
#include <fstream>
#include <algorithm>
#include "meshoptimizer.h"

using namespace rv;

std::vector<unsigned int> SkeletalMeshImporter::ProcessIndices(aiMesh* mesh) const
{
    std::vector<unsigned int> indices;
    indices.reserve(mesh->mNumFaces * 3);
    for (unsigned int i = 0; i < mesh->mNumFaces; i++)
    {
        const aiFace& face = mesh->mFaces[i];
        if (face.mNumIndices != 3)
            continue;

        if (face.mIndices[0] >= mesh->mNumVertices ||
            face.mIndices[1] >= mesh->mNumVertices ||
            face.mIndices[2] >= mesh->mNumVertices)
            continue;

        indices.insert(indices.end(), face.mIndices, face.mIndices + 3);
    }
    return indices;
}

std::vector<SkeletalVertex> SkeletalMeshImporter::ProcessVertices(
    aiMesh* mesh,
    const std::unordered_map<std::string, int32_t>& boneNameToIndex) const
{
    std::vector<SkeletalVertex> vertices(mesh->mNumVertices);
    bool hasNormals = mesh->HasNormals();
    bool hasTangents = mesh->HasTangentsAndBitangents();
    bool hasTexCoords = mesh->mTextureCoords[0] != nullptr;

    for (unsigned int i = 0; i < mesh->mNumVertices; i++)
    {
        const auto& pos = mesh->mVertices[i];
        vertices[i].position = glm::vec3(pos.x, pos.y, pos.z);

        vertices[i].normal = hasNormals
            ? glm::vec3(mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z)
            : glm::vec3(0.0f);

        if (hasTangents)
            vertices[i].tangent = glm::vec3(mesh->mTangents[i].x, mesh->mTangents[i].y, mesh->mTangents[i].z);

        vertices[i].texCoord = hasTexCoords
            ? glm::vec2(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y)
            : glm::vec2(0.0f);
    }

    std::vector<std::vector<BoneWeight>> influences(mesh->mNumVertices);

    for (uint32_t b = 0; b < mesh->mNumBones; ++b)
    {
        aiBone* bone = mesh->mBones[b];
        std::string name = bone->mName.C_Str();

        auto it = boneNameToIndex.find(name);
        if (it == boneNameToIndex.end())
        {
            LOG_WARN("Skeletal mesh '{}': bone '{}' was not found in the skeleton, skipping", mesh->mName.C_Str(), name);
            continue;
        }
        int32_t boneIndex = it->second;

        for (uint32_t w = 0; w < bone->mNumWeights; ++w)
        {
            const auto& vw = bone->mWeights[w];
            if (vw.mVertexId >= mesh->mNumVertices) continue;
            influences[vw.mVertexId].push_back({ boneIndex, vw.mWeight });
        }
    }

    uint32_t unweightedCount = 0;
    for (uint32_t i = 0; i < mesh->mNumVertices; ++i)
    {
        for (size_t k = 0; k < 4; ++k)
        {
            vertices[i].boneIDs[k] = 0;
            vertices[i].weights[k] = 0.0f;
        }

        auto& infl = influences[i];

        if (infl.empty())
        {
            vertices[i].boneIDs[0] = 0;
            vertices[i].weights[0] = 1.0f;
            ++unweightedCount;
            continue;
        }

        std::sort(infl.begin(), infl.end(),
            [](const BoneWeight& a, const BoneWeight& b) { return a.weight > b.weight; });

        size_t count = std::min<size_t>(infl.size(), 4);
        float sum = 0.0f;
        for (size_t k = 0; k < count; ++k)
            sum += infl[k].weight;

        if (sum <= 0.0f)
        {
            vertices[i].boneIDs[0] = 0;
            vertices[i].weights[0] = 1.0f;
            continue;
        }

        for (size_t k = 0; k < count; ++k)
        {
            vertices[i].boneIDs[k] = static_cast<uint32_t>(infl[k].boneIndex);
            vertices[i].weights[k] = infl[k].weight / sum;
        }
    }

    if (unweightedCount > 0)
        LOG_WARN("Skeletal mesh '{}': {} vertices have no bone weights and were assigned to the root bone", mesh->mName.C_Str(), unweightedCount);

    return vertices;
}

std::vector<BlendShapeData> SkeletalMeshImporter::ProcessBlendShapes(aiMesh* mesh) const
{
    std::vector<BlendShapeData> result;
    if (!mesh || mesh->mNumAnimMeshes == 0 || !mesh->mAnimMeshes)
        return result;

    result.reserve(mesh->mNumAnimMeshes);
    const bool baseHasNormals = mesh->HasNormals();

    for (unsigned int t = 0; t < mesh->mNumAnimMeshes; ++t)
    {
        aiAnimMesh* am = mesh->mAnimMeshes[t];
        BlendShapeData shape;
        if (am && am->mName.length > 0)
            shape.name = am->mName.C_Str();
        else
            shape.name = "BlendShape_" + std::to_string(t);

        if (!am || !am->HasPositions() || am->mNumVertices != mesh->mNumVertices)
        {
            LOG_WARN("Skeletal mesh '{}': anim mesh '{}' (index {}) vertex count mismatch or missing positions (got {}, expected {})",
                mesh->mName.C_Str(), shape.name, t, am ? am->mNumVertices : 0, mesh->mNumVertices);
            result.push_back(std::move(shape));
            continue;
        }

        const bool hasNormals = baseHasNormals && am->HasNormals();

        for (unsigned int v = 0; v < mesh->mNumVertices; ++v)
        {
            const aiVector3D& basePos = mesh->mVertices[v];
            const aiVector3D& targetPos = am->mVertices[v];
            glm::vec3 dPos(targetPos.x - basePos.x, targetPos.y - basePos.y, targetPos.z - basePos.z);

            glm::vec3 dNrm(0.0f);
            if (hasNormals)
            {
                const aiVector3D& baseNrm = mesh->mNormals[v];
                const aiVector3D& targetNrm = am->mNormals[v];
                dNrm = glm::vec3(targetNrm.x - baseNrm.x, targetNrm.y - baseNrm.y, targetNrm.z - baseNrm.z);
            }

            if (glm::dot(dPos, dPos) > 1e-10f || glm::dot(dNrm, dNrm) > 1e-10f)
            {
                BlendShapeDelta delta;
                delta.vertexIndex = v;
                delta.deltaPosition = dPos;
                delta.deltaNormal = dNrm;
                shape.deltas.push_back(delta);
            }
        }

        result.push_back(std::move(shape));
    }

    return result;
}

void SkeletalMeshImporter::OptimizeMesh(
    std::vector<SkeletalVertex>& outVertices,
    std::vector<unsigned int>& outIndices) const
{
    size_t vertexCount = outVertices.size();
    size_t indexCount = outIndices.size();
    if (vertexCount == 0 || indexCount < 3 || (indexCount % 3) != 0) return;

    std::vector<unsigned int> remap(vertexCount);
    size_t newVertexCount = meshopt_generateVertexRemap(
        remap.data(), outIndices.data(), indexCount,
        outVertices.data(), vertexCount, sizeof(SkeletalVertex));

    if (newVertexCount == 0) return;

    std::vector<unsigned int> remappedIndices(indexCount);
    std::vector<SkeletalVertex> remappedVertices(newVertexCount);

    meshopt_remapIndexBuffer(remappedIndices.data(), outIndices.data(), indexCount, remap.data());
    meshopt_remapVertexBuffer(remappedVertices.data(), outVertices.data(), vertexCount,
        sizeof(SkeletalVertex), remap.data());

    outIndices = std::move(remappedIndices);
    outVertices = std::move(remappedVertices);
    vertexCount = newVertexCount;

    meshopt_optimizeVertexCache(outIndices.data(), outIndices.data(), indexCount, vertexCount);

    meshopt_optimizeOverdraw(
        outIndices.data(), outIndices.data(), indexCount,
        reinterpret_cast<const float*>(outVertices.data()),
        vertexCount, sizeof(SkeletalVertex), 1.05f);

    size_t finalVertexCount = meshopt_optimizeVertexFetch(
        outVertices.data(), outIndices.data(), indexCount,
        outVertices.data(), vertexCount, sizeof(SkeletalVertex));

    outVertices.resize(finalVertexCount);
}

bool SkeletalMeshImporter::WriteMeshCache(
    const std::filesystem::path& outPath,
    const std::string& meshName,
    const std::vector<SkeletalVertex>& vertices,
    const std::vector<unsigned int>& indices,
    const AABB& aabb,
    const std::vector<BlendShapeData>& blendShapes) const
{
    std::filesystem::create_directories(outPath.parent_path());

    std::ofstream file(outPath, std::ios::binary);
    if (!file)
    {
        LOG_ERROR("Cannot write: {}", outPath.string());
        return false;
    }

    SkeletalMeshCacheHeader header{};
    header.version = SKMESH_CACHE_VERSION;
    header.vertexCount = static_cast<uint32_t>(vertices.size());
    header.indexCount = static_cast<uint32_t>(indices.size());

    file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    file.write(reinterpret_cast<const char*>(&aabb), sizeof(AABB));

    uint32_t nameLen = static_cast<uint32_t>(meshName.size());
    file.write(reinterpret_cast<const char*>(&nameLen), sizeof(nameLen));
    file.write(meshName.data(), nameLen);

    file.write(reinterpret_cast<const char*>(vertices.data()),
        vertices.size() * sizeof(SkeletalVertex));
    file.write(reinterpret_cast<const char*>(indices.data()),
        indices.size() * sizeof(unsigned int));

    uint32_t blendShapeCount = static_cast<uint32_t>(blendShapes.size());
    file.write(reinterpret_cast<const char*>(&blendShapeCount), sizeof(blendShapeCount));
    for (const auto& shape : blendShapes)
    {
        uint32_t shapeNameLen = static_cast<uint32_t>(shape.name.size());
        file.write(reinterpret_cast<const char*>(&shapeNameLen), sizeof(shapeNameLen));
        if (shapeNameLen > 0)
            file.write(shape.name.data(), shapeNameLen);

        uint32_t deltaCount = static_cast<uint32_t>(shape.deltas.size());
        file.write(reinterpret_cast<const char*>(&deltaCount), sizeof(deltaCount));
        if (deltaCount > 0)
        {
            file.write(reinterpret_cast<const char*>(shape.deltas.data()),
                deltaCount * sizeof(BlendShapeDelta));
        }
    }

    return file.good();
}

bool SkeletalMeshImporter::ImportFromScene(
    const aiScene* scene,
    const std::filesystem::path& sourcePath,
    AssetRegistry& registry,
    const std::unordered_map<std::string, int32_t>& boneNameToIndex,
    std::unordered_map<unsigned int, AssetUUID>& outSkeletalMeshMap,
    const std::vector<std::string>& meshNames,
    bool optimize)
{
    if (scene->mNumMeshes == 0 || boneNameToIndex.empty()) return false;

    auto cacheRoot = registry.GetAssetDir() / ".cache";
    std::filesystem::create_directories(cacheRoot);

    bool any = false;
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i)
    {
        aiMesh* mesh = scene->mMeshes[i];
        if (!outSkeletalMeshMap.empty())
        {
            if (outSkeletalMeshMap.find(i) == outSkeletalMeshMap.end())
                continue;
        }
        else
        {
            if (mesh->mNumBones == 0)
                continue;
        }

        std::string meshName;
        if (i < meshNames.size() && !meshNames[i].empty())
            meshName = meshNames[i];
        else
        {
            meshName = mesh->mName.C_Str();
            if (meshName.empty()) meshName = "SkeletalMesh_" + std::to_string(i);
        }

        AssetUUID meshUUID;
        auto existIt = outSkeletalMeshMap.find(i);
        if (existIt != outSkeletalMeshMap.end() && existIt->second.IsValid())
            meshUUID = existIt->second;
        else
        {
            meshUUID = AssetUUID{};
            outSkeletalMeshMap[i] = meshUUID;
        }

        auto cachePath = cacheRoot / (meshUUID.ToString() + ".rskmesh");

        auto vertices = ProcessVertices(mesh, boneNameToIndex);
        auto indices = ProcessIndices(mesh);
        auto blendShapes = ProcessBlendShapes(mesh);
        if (vertices.empty() || indices.empty())
        {
            LOG_WARN("Skeletal Mesh '{}' (index {}) has no valid vertices or triangles, skipping.", meshName, i);
            outSkeletalMeshMap.erase(i);
            continue;
        }
        if (optimize && blendShapes.empty())
        {
            OptimizeMesh(vertices, indices);
        }
        else if (optimize && !blendShapes.empty())
        {
            meshopt_optimizeVertexCache(indices.data(), indices.data(), indices.size(), vertices.size());
        }
        if (vertices.empty() || indices.empty())
        {
            LOG_WARN("Skeletal Mesh '{}' (index {}) has no valid vertices or triangles after optimization, skipping.", meshName, i);
            outSkeletalMeshMap.erase(i);
            continue;
        }

        aiVector3D mn = mesh->mAABB.mMin, mx = mesh->mAABB.mMax;
        AABB aabb(glm::vec3(mn.x, mn.y, mn.z), glm::vec3(mx.x, mx.y, mx.z));

        if (!WriteMeshCache(cachePath, meshName, vertices, indices, aabb, blendShapes))
        {
            LOG_ERROR("Failed to write skeletal mesh cache for mesh {}", i);
            outSkeletalMeshMap.erase(i);
            continue;
        }

        registry.RegisterSubAsset(meshUUID, cachePath, "SkeletalMeshImporter");
        AssetManager::Get().Unload(meshUUID);
        any = true;
    }

    return any;
}