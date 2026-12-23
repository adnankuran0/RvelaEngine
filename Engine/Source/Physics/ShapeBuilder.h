#pragma once
#include "Jolt/Jolt.h"
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include "entt/entt.h"
#include "Asset/AssetUUID.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <unordered_map>

namespace rv {
class MeshAsset;
struct TransformComponent;
struct MeshComponent;
}

namespace rv::Physics {

class ShapeBuilder
{
public:
	JPH::ShapeRefC BuildShape(entt::registry& registry, entt::entity e);
	void ClearCache();

	JPH::ShapeRefC CreateMeshShape(const MeshAsset& mesh, float activeEdgeThreshold, int maxTrianglesPerLeaf, const glm::mat3* vertexTransform = nullptr);
	JPH::ShapeRefC CreateConvexHullShape(const MeshAsset& mesh, float maxConvexRadius, const glm::mat3* vertexTransform = nullptr);
	static JPH::ShapeRefC TryApplyScale(JPH::ShapeRefC shape, const glm::vec3& scale);

private:
	struct ShapeCacheKey
	{
		AssetUUID assetUUID = AssetUUID::Invalid();
		uint32_t paramBits = 0;
		int32_t extraParam = 0;
		bool isConvexHull = false;

		bool operator==(const ShapeCacheKey& other) const
		{
			return assetUUID == other.assetUUID &&
				paramBits == other.paramBits &&
				extraParam == other.extraParam &&
				isConvexHull == other.isConvexHull;
		}
	};

	struct ShapeCacheKeyHash
	{
		size_t operator()(const ShapeCacheKey& k) const
		{
			size_t h = std::hash<AssetUUID>{}(k.assetUUID);
			h ^= std::hash<uint32_t>{}(k.paramBits) + 0x9e3779b9 + (h << 6) + (h >> 2);
			h ^= std::hash<int32_t>{}(k.extraParam) + 0x9e3779b9 + (h << 6) + (h >> 2);
			h ^= std::hash<bool>{}(k.isConvexHull) + 0x9e3779b9 + (h << 6) + (h >> 2);
			return h;
		}
	};

	struct ShapeBuildParams
	{
		entt::registry* registry;
		entt::entity entity;
		glm::vec3 relPos;
		glm::quat relRot;
		glm::vec3 relScale;
		MeshComponent* meshComponent;
		JPH::StaticCompoundShapeSettings* compoundSettings;
	};

	void TraverseHierarchy(
		entt::registry& registry,
		entt::entity root,
		entt::entity curr,
		const glm::vec3& rootWorldPos,
		const glm::quat& invRootRot,
		JPH::StaticCompoundShapeSettings& compound,
		size_t& colliderCount);

	bool TryAddBoxShape(ShapeBuildParams& params);
	bool TryAddSphereShape(ShapeBuildParams& params);
	bool TryAddCapsuleShape(ShapeBuildParams& params);
	bool TryAddCylinderShape(ShapeBuildParams& params);
	bool TryAddMeshShape(ShapeBuildParams& params);
	bool TryAddConvexHullShape(ShapeBuildParams& params);

	void AddPartToCompound(ShapeBuildParams& params, JPH::ShapeRefC shape, const glm::vec3& offset);

	std::unordered_map<ShapeCacheKey, JPH::ShapeRefC, ShapeCacheKeyHash> m_ShapeCache;
};

}
