#include "rvelapch.h"
#include "TerrainColliderComponent.h"

namespace rv {

json TerrainColliderComponent::Serialize() const
{
    json j;
    j["friction"] = friction;
    j["restitution"] = restitution;
    j["includeTreeColliders"] = includeTreeColliders;
    j["collisionLayer"] = collisionFilter.layer;
    j["collisionMask"] = collisionFilter.mask;
    return j;
}

void TerrainColliderComponent::Deserialize(const json& j)
{
    friction = j.value("friction", friction);
    restitution = j.value("restitution", restitution);
    includeTreeColliders = j.value("includeTreeColliders", includeTreeColliders);
    collisionFilter.layer = j.value("collisionLayer", 1u);
    collisionFilter.mask = j.value("collisionMask", 0xFFFFFFFFu);

    runtimeBodyID = JPH::BodyID();
    runtimeTreeBodyIDs.clear();
    builtAssetUUID = AssetUUID::Invalid();
    builtHeightRevision = 0;
    builtHoleRevision = 0;
    builtTreeRevision = 0;
    builtTreePrefabs.clear();
    treeShapeCache.reset();
    m_Dirty = true;
}

}
