#pragma once
#include "Jolt/Jolt.h"
#include "Jolt/Physics/PhysicsSystem.h"
#include "Jolt/Core/TempAllocator.h"
#include "entt/entt.h"

namespace rv {
class Scene;
class TerrainAsset;
struct TerrainColliderComponent;
struct TransformComponent;
}

namespace rv::Physics {

class ShapeBuilder;
class UserDataPool;

class TerrainPhysicsBuilder
{
public:
	static void BuildTerrainBodies(
		Scene& scene,
		JPH::PhysicsSystem& physicsSystem,
		JPH::TempAllocator& tempAllocator,
		ShapeBuilder& shapeBuilder,
		UserDataPool& userDataPool);

	static void DestroyTerrainColliderBodies(
		JPH::PhysicsSystem& physicsSystem,
		UserDataPool& userDataPool,
		TerrainColliderComponent& tc);

private:
	static void RebuildTerrainTreeBodies(
		JPH::PhysicsSystem& physicsSystem,
		ShapeBuilder& shapeBuilder,
		UserDataPool& userDataPool,
		entt::entity e,
		TerrainColliderComponent& tc,
		const TransformComponent& transform,
		const TerrainAsset& asset, bool forceAll = true);
};

}
