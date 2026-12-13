#pragma once
#include "Jolt/Jolt.h"
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include "ObjectLayerPairFilter.h"
#include "BroadPhaseLayer.h"
#include "ObjectVsBroadPhaseLayerFilter.h"
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "ContactListener.h"
#include "CharacterContactListener.h"
#include "BodyActivationListener.h"
#include "entt/entt.h"
#include "ShapeBuilder.h"
#include "PhysicsWorld.h"
#include "UserData.h"
#include "PhysicsDebugDrawer.h"

namespace rv {

class Scene;
class Camera;
struct RigidbodyComponent;
struct CharacterBodyComponent;
struct PhysicsConstraintComponent;
struct TerrainColliderComponent;

struct PhysicsStats
{
	uint32_t totalBodies = 0;
	uint32_t activeBodies = 0;
	uint32_t staticBodies = 0;
	uint32_t dynamicBodies = 0;
	uint32_t kinematicBodies = 0;
	uint32_t characterBodies = 0;
	uint32_t totalColliders = 0;
	float stepTimeMs = 0.0f;
};

class PhysicsSystem
{
public:
	PhysicsSystem(Scene& scene);
	void OnStart();
	void OnStop();
	void Step(float dt);
	void Update();
	void DebugDraw(Camera& camera);
	void BuildBodiesForHierarchy(entt::entity root);
	PhysicsStats GetStats();
	inline Physics::PhysicsWorld& GetPhysicsWorld() { return m_PhysicsWorld; }
	std::vector<Physics::CollisionEvent> FlushEvents()
	{
		std::lock_guard lock(m_CollisionEventMutex);
		std::vector<Physics::CollisionEvent> events;
		events.swap(m_CollisionEventQueue);
		return events;
	}

private:
	void BindCallbacks();

	void BuildBodies();
	void RebuildDirtyShapes();
	void SyncDirtyRigidbodies();
	void BuildRigidbody(entt::entity e);
	void BuildRigidbodies();
	void BuildCharacterBody(entt::entity e);
	void BuildCharacterBodies();
	void BuildTerrainBodies();
	void BuildConstraints();

	void SyncBodiesFromTransforms();
	void SyncTransforms();
	void SyncBodyTransforms();
	void SyncCharacterTransforms();

	JPH::BodyCreationSettings BuildBodyCreationSettings(RigidbodyComponent& rbComp, TransformComponent& tComp);
	JPH::Ref<JPH::CharacterVirtualSettings> BuildCharacterBodyCreationSettings(CharacterBodyComponent& cbComp, TransformComponent& tComp);
	void UpdateCharacters(float dt); // TODO: think about seperate MoveAndSlide function
	inline JPH::BodyInterface& BodyInterface() { return m_PhysicsSystem.GetBodyInterface(); }

	bool HasAnyCollider(entt::registry& reg, entt::entity e);
	entt::entity FindAttachedBodyEntity(entt::registry& reg, entt::entity e);
	bool IsAnyColliderDirty(entt::entity e);
	bool IsAnyColliderInHierarchyDirty(entt::entity root);
	bool IsAnyColliderInHierarchyDirtyImpl(entt::registry& reg, entt::entity root, entt::entity curr);
	void ClearColliderDirtyFlags(entt::entity e);
	void ClearColliderDirtyFlagsInHierarchy(entt::entity root);
	void ClearColliderDirtyFlagsInHierarchyImpl(entt::registry& reg, entt::entity root, entt::entity curr);
	bool CheckAndUpdateHierarchyTransformsDirty(entt::entity root, bool isCharacter);
	struct ColliderTransformSnapshot
	{
		entt::entity entity = entt::null;
		glm::vec3 relPos{ 0.0f };
		glm::quat relRot{ 1.0f, 0.0f, 0.0f, 0.0f };
		glm::vec3 relScale{ 1.0f };
	};

	void GatherColliderSnapshots(
		entt::registry& reg,
		entt::entity root,
		entt::entity curr,
		const glm::vec3& rootWorldPos,
		const glm::quat& invRootRot,
		std::vector<ColliderTransformSnapshot>& out);
	void InvalidateEntityConstraints(entt::registry& reg, entt::entity e);

	void OnRigidbodyDestroyed(entt::registry& reg, entt::entity e);
	void OnCharacterBodyDestroyed(entt::registry& reg, entt::entity e);
	void OnConstraintDestroyed(entt::registry& reg, entt::entity e);
	void OnTerrainColliderDestroyed(entt::registry& reg, entt::entity e);
	void OnTerrainComponentDestroyed(entt::registry& reg, entt::entity e);
	void OnShapeChanged(entt::registry& reg, entt::entity e);
private:
	unsigned int m_MaxBodies = 1024;
	unsigned int m_NumBodyMutexes = 0;
	unsigned int m_MaxBodyPairs = 1024;
	unsigned int m_MaxContactConstraints = 1024;
	int m_CollisionSteps = 2;

	Scene& m_Scene;

	JPH::TempAllocatorImpl m_TempAllocator;
	JPH::JobSystemThreadPool m_JobSystem;

	Physics::BPLayerInterfaceImpl m_BroadPhaseLayerInterface;
	Physics::ObjectVsBroadPhaseLayerFilterImpl m_ObjectVsBroadPhaseLayerFilter;
	Physics::ObjectLayerPairFilterImpl m_ObjectVsObjectLayerFilter;
	JPH::CharacterVsCharacterCollisionSimple m_CharacterVsCharacterCollision;

	JPH::PhysicsSystem m_PhysicsSystem;

	Physics::BodyActivationListener m_BodyActivationListener;
	Physics::ContactListener m_ContactListener;
	Physics::CharacterContactListener m_CharacterContactListener;

	Physics::ShapeBuilder m_ShapeBuilder;

	Physics::PhysicsWorld m_PhysicsWorld;

	Physics::UserDataPool m_UserDataPool;

	std::mutex m_CollisionEventMutex;
	std::vector<Physics::CollisionEvent> m_CollisionEventQueue;

	Physics::PhysicsDebugDrawer m_DebugDrawer;

	std::unordered_map<entt::entity, std::vector<ColliderTransformSnapshot>> m_ColliderHierarchyCache;
	std::vector<ColliderTransformSnapshot> m_ScratchSnapshots;
	float m_StepTimeMs = 0.0f;
};

}
