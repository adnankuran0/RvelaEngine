#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include "Asset/AssetUUID.h"
#include "Asset/Types/PrefabAsset.h"
#include "Core/Ref.h"
#include "Physics/CollisionFilter.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>
#include <unordered_map>
#include <vector>
#include <memory>
#include <cstdint>

namespace rv {

using json = nlohmann::json;

struct TerrainTreeShapeCache;

struct TerrainColliderComponent
{
    float friction = 0.6f;
    float restitution = 0.0f;
    bool includeTreeColliders = true;
    Physics::CollisionFilter collisionFilter;

    JPH::BodyID runtimeBodyID{};
    struct TreeBody
    {
        uint32_t cell;
        JPH::BodyID id;
    };
    std::vector<TreeBody> runtimeTreeBodyIDs;

    AssetUUID builtAssetUUID = AssetUUID::Invalid();
    uint32_t builtHeightResolution = 0;
    float builtWorldWidth = 0.0f;
    float builtWorldLength = 0.0f;
    float builtMaxHeight = 0.0f;
    uint64_t builtHeightRevision = 0;
    uint64_t builtHoleRevision = 0;
    uint64_t builtTreeRevision = 0;
    std::shared_ptr<TerrainTreeShapeCache> treeShapeCache;
    std::unordered_map<AssetUUID, Ref<PrefabAsset>> builtTreePrefabs;

    glm::vec3 cachedWorldPos{ 0.0f };
    glm::quat cachedWorldRot{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 cachedWorldScale{ 1.0f };

    void SetDirty() { m_Dirty = true; }
    void ClearDirty() { m_Dirty = false; }
    bool IsDirty() const { return m_Dirty; }

    json Serialize() const;
    void Deserialize(const json& j);

private:
    bool m_Dirty = true;
};

}
