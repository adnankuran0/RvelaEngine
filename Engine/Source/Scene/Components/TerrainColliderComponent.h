#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include "Asset/AssetUUID.h"
#include "Physics/CollisionFilter.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>
#include <vector>
#include <cstdint>

namespace rv {

using json = nlohmann::json;

struct TerrainColliderComponent
{
    float friction = 0.6f;
    float restitution = 0.0f;
    bool includeTreeColliders = true;
    Physics::CollisionFilter collisionFilter;

    JPH::BodyID runtimeBodyID{};
    std::vector<JPH::BodyID> runtimeTreeBodyIDs;

    AssetUUID builtAssetUUID = AssetUUID::Invalid();
    uint32_t builtHeightResolution = 0;
    float builtWorldWidth = 0.0f;
    float builtWorldLength = 0.0f;
    float builtMaxHeight = 0.0f;
    uint64_t builtHeightRevision = 0;
    uint64_t builtHoleRevision = 0;
    uint64_t builtTreeRevision = 0;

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
