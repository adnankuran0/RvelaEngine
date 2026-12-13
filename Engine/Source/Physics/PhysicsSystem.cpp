#include "rvelapch.h"
#include "PhysicsSystem.h"
#include <Jolt/Jolt.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>

#include "Layers.h"
#include <algorithm>
#include <cmath>
#include <thread>
#include <chrono>
#include "Scene/Scene.h"
#include <Scene/Components/RigidbodyComponent.h>
#include <Scene/Components/CharacterBodyComponent.h>
#include <Scene/Components/ColliderComponents.h>
#include <Scene/Components/SceneTreeComponent.h>
#include <Scene/Components/PhysicsConstraintComponent.h>
#include <Scene/Components/TerrainComponent.h>
#include <Scene/Components/TerrainColliderComponent.h>
#include <Scene/Components/UUIDComponent.h>

#include "Math/RvelaMath.h"
#include "Math/JoltMath.h"
#include "ShapeBuilder.h"
#include "TerrainPhysicsBuilder.h"
#include "ConstraintBuilder.h"
#include "UserData.h"
#include "Core/ProjectManager.h"

#include "Renderer/DebugRenderer.h"

JPH_SUPPRESS_WARNINGS

using namespace rv;

PhysicsSystem::PhysicsSystem(Scene& scene) :
	m_Scene(scene),
	m_TempAllocator(10 * 1024 * 1024),
	m_JobSystem(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, std::max(1u, std::thread::hardware_concurrency()) - 1)
{
	glm::vec3 gravity(0.0f, -9.81f, 0.0f);
	if (ProjectManager::IsProjectLoaded())
	{
		const auto& s = ProjectManager::GetActiveProject()->GetSettings();
		m_MaxBodies = s.physicsMaxBodies;
		m_MaxBodyPairs = s.physicsMaxBodyPairs;
		m_MaxContactConstraints = s.physicsMaxContactConstraints;
		m_CollisionSteps = std::max(1, s.physicsSubSteps);
		gravity = s.physicsGravity;
	}

	m_PhysicsSystem.Init(m_MaxBodies, m_NumBodyMutexes, m_MaxBodyPairs, m_MaxContactConstraints, 
		m_BroadPhaseLayerInterface, m_ObjectVsBroadPhaseLayerFilter, m_ObjectVsObjectLayerFilter);

	m_PhysicsSystem.SetGravity(JPH::Vec3(gravity.x, gravity.y, gravity.z));

	m_PhysicsSystem.SetBodyActivationListener(&m_BodyActivationListener);
	m_PhysicsSystem.SetContactListener(&m_ContactListener);

	m_PhysicsWorld.Init(m_PhysicsSystem);

	m_CollisionEventQueue.reserve(50);
	m_ContactListener.Init(&m_PhysicsSystem, &m_CollisionEventQueue, &m_CollisionEventMutex);
	m_CharacterContactListener.Init(&m_PhysicsSystem, &m_CollisionEventQueue, &m_CollisionEventMutex);

	BindCallbacks();
}

void PhysicsSystem::Step(float dt)
{
	auto startTime = std::chrono::high_resolution_clock::now();

	BuildBodies();

	if (m_Scene.GetState() == SceneState::PLAY)
		SyncBodiesFromTransforms();

	UpdateCharacters(dt);

	int collisionSteps = m_CollisionSteps;
	if (ProjectManager::IsProjectLoaded())
	{
		const auto& s = ProjectManager::GetActiveProject()->GetSettings();
		collisionSteps = std::max(1, s.physicsSubSteps);
		JPH::Vec3 joltGrav(s.physicsGravity.x, s.physicsGravity.y, s.physicsGravity.z);
		if (m_PhysicsSystem.GetGravity() != joltGrav)
		{
			m_PhysicsSystem.SetGravity(joltGrav);
		}
	}

	m_PhysicsSystem.Update(dt, collisionSteps, &m_TempAllocator, &m_JobSystem);

	SyncTransforms();

	auto endTime = std::chrono::high_resolution_clock::now();
	m_StepTimeMs = std::chrono::duration<float, std::milli>(endTime - startTime).count();
}

PhysicsStats PhysicsSystem::GetStats()
{
	PhysicsStats stats;
	stats.stepTimeMs = m_StepTimeMs;

	auto& reg = m_Scene.GetRegistry();
	auto rbView = reg.view<RigidbodyComponent>();
	for (auto e : rbView)
	{
		stats.totalBodies++;
		const auto& rb = rbView.get<RigidbodyComponent>(e);
		if (rb.bodyType == Physics::MotionType::STATIC)
			stats.staticBodies++;
		else if (rb.bodyType == Physics::MotionType::DYNAMIC)
			stats.dynamicBodies++;
		else if (rb.bodyType == Physics::MotionType::KINEMATIC)
			stats.kinematicBodies++;
	}

	auto cbView = reg.view<CharacterBodyComponent>();
	stats.characterBodies = static_cast<uint32_t>(cbView.size());

	stats.totalColliders += static_cast<uint32_t>(reg.view<BoxColliderComponent>().size());
	stats.totalColliders += static_cast<uint32_t>(reg.view<SphereColliderComponent>().size());
	stats.totalColliders += static_cast<uint32_t>(reg.view<CapsuleColliderComponent>().size());
	stats.totalColliders += static_cast<uint32_t>(reg.view<CylinderColliderComponent>().size());
	stats.totalColliders += static_cast<uint32_t>(reg.view<MeshColliderComponent>().size());
	stats.totalColliders += static_cast<uint32_t>(reg.view<ConvexHullColliderComponent>().size());

	auto terrainColView = reg.view<TerrainColliderComponent>();
	for (auto e : terrainColView)
	{
		const auto& tc = terrainColView.get<TerrainColliderComponent>(e);
		if (!tc.runtimeBodyID.IsInvalid())
		{
			stats.totalBodies++;
			stats.staticBodies++;
			stats.totalColliders++;
		}
		uint32_t treeBodies = static_cast<uint32_t>(tc.runtimeTreeBodyIDs.size());
		stats.totalBodies += treeBodies;
		stats.staticBodies += treeBodies;
		stats.totalColliders += treeBodies;
	}

	if (m_Scene.GetState() == SceneState::PLAY)
	{
		stats.activeBodies = m_PhysicsSystem.GetNumActiveBodies(JPH::EBodyType::RigidBody);
	}

	return stats;
}

void PhysicsSystem::DebugDraw()
{
	JPH::BodyManager::DrawSettings settings;
	settings.mDrawShapeWireframe = true;

	// draw rigidbodies
	m_PhysicsSystem.DrawBodies(settings, &m_DebugRenderer);
	m_PhysicsSystem.DrawConstraints(&m_DebugRenderer);

	// draw character bodies
	auto view = m_Scene.GetRegistry().view<CharacterBodyComponent>();
	for (auto e : view)
	{
		if (!m_Scene.IsEntityActive(e)) continue;

		auto& cb = view.get<CharacterBodyComponent>(e);
		if (!cb.character) continue;

		JPH::ShapeRefC shape = cb.character->GetShape();

		shape->Draw(
			&m_DebugRenderer,
			cb.character->GetCenterOfMassTransform(),
			JPH::Vec3::sReplicate(1.0f),
			JPH::Color::sGreen,
			false,
			false
		);
	}
}


void PhysicsSystem::Update()
{
	BuildBodies();
	if (DebugRenderer::Get().GetSettings().drawColliders)
		DebugDraw();

	if (m_Scene.GetState() == SceneState::EDIT)
		SyncBodiesFromTransforms();
}

void PhysicsSystem::OnStart()
{
	BuildBodies();
	m_PhysicsSystem.OptimizeBroadPhase();
}

void PhysicsSystem::OnStop()
{
	auto rbView = m_Scene.GetRegistry().view<RigidbodyComponent>();
	for (auto e : rbView)
	{
		auto& rb = rbView.get<RigidbodyComponent>(e);
		if (!rb.RuntimeBodyID.IsInvalid())
		{
			BodyInterface().RemoveBody(rb.RuntimeBodyID);
			BodyInterface().DestroyBody(rb.RuntimeBodyID);
			rb.RuntimeBodyID = JPH::BodyID();
		}
	}

	auto cbView = m_Scene.GetRegistry().view<CharacterBodyComponent>();
	for (auto e : cbView)
	{
		auto& cb = cbView.get<CharacterBodyComponent>(e);
		if (cb.character)
		{
			m_CharacterVsCharacterCollision.Remove(cb.character);
			cb.character = nullptr;
		}
	}

	auto tcView = m_Scene.GetRegistry().view<TerrainColliderComponent>();
	for (auto e : tcView)
	{
		Physics::TerrainPhysicsBuilder::DestroyTerrainColliderBodies(m_PhysicsSystem, m_UserDataPool, tcView.get<TerrainColliderComponent>(e));
	}

	m_UserDataPool.Clear();
	m_ShapeBuilder.ClearCache();

	{
		std::lock_guard lock(m_CollisionEventMutex);
		m_CollisionEventQueue.clear();
	}

	m_ContactListener.Clear();
	m_CharacterContactListener.Clear();

	m_ColliderHierarchyCache.clear();
	auto constraintView = m_Scene.GetRegistry().view<PhysicsConstraintComponent>();
	for (auto e : constraintView)
	{
		auto& comp = constraintView.get<PhysicsConstraintComponent>(e);
		Physics::ConstraintBuilder::RemoveConstraintComponent(m_PhysicsSystem, comp);
		comp.SetDirty();
	}
	m_PhysicsWorld.DestroyAllDynamicConstraints();

	m_StepTimeMs = 0.0f;
}

void PhysicsSystem::BindCallbacks()
{
	auto& reg = m_Scene.GetRegistry();

	reg.on_destroy<RigidbodyComponent>().connect<&PhysicsSystem::OnRigidbodyDestroyed>(this);
	reg.on_destroy<CharacterBodyComponent>().connect<&PhysicsSystem::OnCharacterBodyDestroyed>(this);
	reg.on_destroy<PhysicsConstraintComponent>().connect<&PhysicsSystem::OnConstraintDestroyed>(this);
	reg.on_destroy<TerrainColliderComponent>().connect<&PhysicsSystem::OnTerrainColliderDestroyed>(this);
	reg.on_destroy<TerrainComponent>().connect<&PhysicsSystem::OnTerrainComponentDestroyed>(this);

	reg.on_destroy<BoxColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_construct<BoxColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_destroy<SphereColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_construct<SphereColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_destroy<CapsuleColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_construct<CapsuleColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_destroy<CylinderColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_construct<CylinderColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_destroy<MeshColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_construct<MeshColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_destroy<ConvexHullColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
	reg.on_construct<ConvexHullColliderComponent>().connect<&PhysicsSystem::OnShapeChanged>(this);
}


void PhysicsSystem::BuildBodies()
{
	RebuildDirtyShapes();
	SyncDirtyRigidbodies();
	BuildRigidbodies();
	BuildCharacterBodies();
	BuildTerrainBodies();
	BuildConstraints();
}

void PhysicsSystem::BuildBodiesForHierarchy(entt::entity root)
{
	auto& reg = m_Scene.GetRegistry();
	if (root == entt::null || !reg.valid(root))
		return;

	std::vector<entt::entity> entities;
	std::vector<entt::entity> stack;
	stack.push_back(root);

	while (!stack.empty())
	{
		entt::entity curr = stack.back();
		stack.pop_back();

		if (curr == entt::null || !reg.valid(curr) || !m_Scene.IsEntityActive(curr))
			continue;

		entities.push_back(curr);

		if (auto* tree = reg.try_get<SceneTreeComponent>(curr))
		{
			for (entt::entity child : tree->children)
				stack.push_back(child);
		}
	}

	bool hasTerrain = false;
	for (entt::entity e : entities)
	{
		if (reg.all_of<RigidbodyComponent>(e))
			BuildRigidbody(e);
		if (reg.all_of<CharacterBodyComponent>(e))
			BuildCharacterBody(e);
		if (reg.all_of<TerrainColliderComponent>(e))
			hasTerrain = true;
	}

	if (hasTerrain)
		BuildTerrainBodies();

	for (entt::entity e : entities)
	{
		if (auto* comp = reg.try_get<PhysicsConstraintComponent>(e))
		{
			if (comp->IsDirty() || !comp->runtimeConstraint)
				Physics::ConstraintBuilder::BuildConstraintComponent(m_PhysicsSystem, reg, e, *comp);
		}
	}
}

void PhysicsSystem::BuildConstraints()
{
	auto& reg = m_Scene.GetRegistry();
	auto view = reg.view<PhysicsConstraintComponent>();
	for (auto e : view)
	{
		auto& comp = view.get<PhysicsConstraintComponent>(e);
		if (comp.IsDirty() || !comp.runtimeConstraint)
		{
			Physics::ConstraintBuilder::BuildConstraintComponent(m_PhysicsSystem, reg, e, comp);
		}
	}
}

void PhysicsSystem::RebuildDirtyShapes()
{
	auto rbView = m_Scene.GetRegistry().view<RigidbodyComponent>();
	for (auto e : rbView)
	{
		if (!m_Scene.IsEntityActive(e)) continue;

		auto& rb = m_Scene.GetRegistry().get<RigidbodyComponent>(e);
		if (rb.RuntimeBodyID.IsInvalid()) continue;

		CheckAndUpdateHierarchyTransformsDirty(e, false);

		bool dirty = rb.IsShapeDirty() || IsAnyColliderInHierarchyDirty(e);
		if (!dirty) continue;

		JPH::ShapeRefC newShape = m_ShapeBuilder.BuildShape(m_Scene.GetRegistry(), e);
		BodyInterface().SetShape(rb.RuntimeBodyID, newShape, false, JPH::EActivation::Activate);

		ClearColliderDirtyFlagsInHierarchy(e);

		rb.ClearShapeDirty();

	}

	auto cbView = m_Scene.GetRegistry().view<CharacterBodyComponent>();
	for (auto e : cbView)
	{
		if (!m_Scene.IsEntityActive(e)) continue;

		auto& cb = m_Scene.GetRegistry().get<CharacterBodyComponent>(e);
		if (!cb.character) continue;

		CheckAndUpdateHierarchyTransformsDirty(e, true);

		bool dirty = cb.IsShapeDirty() || IsAnyColliderInHierarchyDirty(e);
		if (!dirty) continue;

		JPH::ShapeRefC newShape = m_ShapeBuilder.BuildShape(m_Scene.GetRegistry(), e);
		cb.character->SetShape(
			newShape,
			FLT_MAX,
			m_PhysicsSystem.GetDefaultBroadPhaseLayerFilter(Physics::Layers::MOVING),
			m_PhysicsSystem.GetDefaultLayerFilter(Physics::Layers::MOVING),
			{}, {},
			m_TempAllocator
		);

		ClearColliderDirtyFlagsInHierarchy(e);

		cb.ClearShapeDirty();
	}
}

void PhysicsSystem::SyncDirtyRigidbodies()
{
	auto& reg = m_Scene.GetRegistry();
	auto rbView = reg.view<RigidbodyComponent>();
	for (auto e : rbView)
	{
		if (!m_Scene.IsEntityActive(e)) continue;

		auto& rb = rbView.get<RigidbodyComponent>(e);
		if (!rb.IsBodyDirty()) continue;

		if (rb.RuntimeBodyID.IsInvalid())
		{
			rb.ClearBodyDirty();
			continue;
		}

		JPH::EMotionType targetMotionType = JPH::EMotionType::Static;
		if (rb.bodyType == Physics::MotionType::DYNAMIC)
			targetMotionType = JPH::EMotionType::Dynamic;
		else if (rb.bodyType == Physics::MotionType::KINEMATIC)
			targetMotionType = JPH::EMotionType::Kinematic;

		bool needsRecreate = false;
		bool motionTypeChanged = false;
		{
			JPH::BodyLockWrite lock(m_PhysicsSystem.GetBodyLockInterface(), rb.RuntimeBodyID);
			if (!lock.Succeeded())
			{
				rb.ClearBodyDirty();
				continue;
			}

			JPH::Body& body = lock.GetBody();
			JPH::EMotionType currentMotionType = body.GetMotionType();
			if (currentMotionType != targetMotionType)
			{
				if (currentMotionType == JPH::EMotionType::Static || targetMotionType == JPH::EMotionType::Static)
				{
					needsRecreate = true;
				}
				else
				{
					motionTypeChanged = true;
				}
			}

			if (!needsRecreate)
			{
				body.SetFriction(rb.friction);
				body.SetRestitution(rb.restitution);
				body.SetIsSensor(rb.isSensor);
				body.SetAllowSleeping(rb.allowSleep);

				if (auto* userData = reinterpret_cast<Physics::UserData*>(body.GetUserData()))
				{
					userData->filter = rb.collisionFilter;
				}

				if (JPH::MotionProperties* mp = body.GetMotionPropertiesUnchecked())
				{
					mp->SetLinearDamping(rb.linearDamping);
					mp->SetAngularDamping(rb.angularDamping);
					mp->SetMaxLinearVelocity(rb.maxLinearVelocity);
					mp->SetMaxAngularVelocity(rb.maxAngularVelocity);
					mp->SetGravityFactor(rb.gravityFactor);

					JPH::EAllowedDOFs dofs = JPH::EAllowedDOFs::None;
					if (!rb.lockRotationX) dofs = dofs | JPH::EAllowedDOFs::RotationX;
					if (!rb.lockRotationY) dofs = dofs | JPH::EAllowedDOFs::RotationY;
					if (!rb.lockRotationZ) dofs = dofs | JPH::EAllowedDOFs::RotationZ;
					if (!rb.lockTranslationX) dofs = dofs | JPH::EAllowedDOFs::TranslationX;
					if (!rb.lockTranslationY) dofs = dofs | JPH::EAllowedDOFs::TranslationY;
					if (!rb.lockTranslationZ) dofs = dofs | JPH::EAllowedDOFs::TranslationZ;

					JPH::MassProperties massProps = body.GetShape()->GetMassProperties();
					if (!rb.autoCalculateMass)
					{
						massProps.ScaleToMass(std::max(rb.mass, 0.001f));
					}
					mp->SetMassProperties(dofs, massProps);
				}
			}
		}

		if (needsRecreate)
		{
			InvalidateEntityConstraints(reg, e);
			Physics::UserData* data = reinterpret_cast<Physics::UserData*>(BodyInterface().GetUserData(rb.RuntimeBodyID));
			m_UserDataPool.Free(data);
			BodyInterface().RemoveBody(rb.RuntimeBodyID);
			BodyInterface().DestroyBody(rb.RuntimeBodyID);
			rb.RuntimeBodyID = JPH::BodyID();
		}
		else
		{
			if (motionTypeChanged)
			{
				BodyInterface().SetMotionType(rb.RuntimeBodyID, targetMotionType, JPH::EActivation::Activate);
			}
			BodyInterface().SetMotionQuality(rb.RuntimeBodyID, rb.useCCD ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete);
			if (targetMotionType != JPH::EMotionType::Static)
			{
				BodyInterface().ActivateBody(rb.RuntimeBodyID);
			}
		}

		rb.ClearBodyDirty();
	}
}

void PhysicsSystem::BuildRigidbody(entt::entity e)
{
	if (!m_Scene.IsEntityActive(e)) return;

	auto& rb = m_Scene.GetComponent<RigidbodyComponent>(e);
	if (!rb.RuntimeBodyID.IsInvalid()) return;

	auto& transform = m_Scene.GetComponent<TransformComponent>(e);
	JPH::BodyCreationSettings settings = BuildBodyCreationSettings(rb, transform);

	Physics::UserData* data = m_UserDataPool.Allocate(rb.collisionFilter, e);
	settings.mUserData = reinterpret_cast<JPH::uint64>(data);

	JPH::ShapeRefC shape = m_ShapeBuilder.BuildShape(m_Scene.GetRegistry(), e);
	settings.SetShape(shape);

	rb.RuntimeBodyID = BodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
	rb.currentPosition = math::FromJoltRVec3(BodyInterface().GetPosition(rb.RuntimeBodyID));
	rb.currentRotation = math::FromJoltQuat(BodyInterface().GetRotation(rb.RuntimeBodyID));
	rb.previousPosition = rb.currentPosition;
	rb.previousRotation = rb.currentRotation;
	rb.interpolationReady = true;
	rb.worldScaleCache = transform.GetWorldScale();

	CheckAndUpdateHierarchyTransformsDirty(e, false);
}

void PhysicsSystem::BuildRigidbodies()
{
	auto rbView = m_Scene.GetRegistry().view<RigidbodyComponent>();
	for (auto& e : rbView)
	{
		BuildRigidbody(e);
	}
}

void PhysicsSystem::BuildCharacterBody(entt::entity e)
{
	if (!m_Scene.IsEntityActive(e)) return;

	auto& cb = m_Scene.GetComponent<CharacterBodyComponent>(e);
	if (cb.character) return;
	auto& transform = m_Scene.GetComponent<TransformComponent>(e);

	auto settings = BuildCharacterBodyCreationSettings(cb, transform);
	auto shape = m_ShapeBuilder.BuildShape(m_Scene.GetRegistry(), e);
	settings->mShape = shape;
	//settings->mInnerBodyShape = shape;
	cb.character = new JPH::CharacterVirtual(
		settings,
		math::ToJoltVec3(transform.GetWorldPosition()),
		math::ToJoltQuat(transform.GetWorldRotation()),
		(int)e,
		&m_PhysicsSystem
	);
	cb.character->SetCharacterVsCharacterCollision(&m_CharacterVsCharacterCollision);
	m_CharacterVsCharacterCollision.Add(cb.character);

	Physics::UserData* data = m_UserDataPool.Allocate(cb.collisionFilter, e);
	cb.character->SetUserData(reinterpret_cast<JPH::uint64>(data));

	cb.character->SetListener(&m_CharacterContactListener);
	cb.currentPosition = math::FromJoltRVec3(cb.character->GetPosition());
	cb.currentRotation = math::FromJoltQuat(cb.character->GetRotation());
	cb.previousPosition = cb.currentPosition;
	cb.previousRotation = cb.currentRotation;
	cb.interpolationReady = true;

	cb.worldScaleCache = transform.GetWorldScale();

	CheckAndUpdateHierarchyTransformsDirty(e, true);
}

void PhysicsSystem::BuildCharacterBodies()
{
	auto cbView = m_Scene.GetRegistry().view<CharacterBodyComponent>();
	for (auto& e : cbView)
	{
		BuildCharacterBody(e);
	}
}

void PhysicsSystem::SyncBodiesFromTransforms()
{
	bool isPlayMode = m_Scene.GetState() == SceneState::PLAY;

	auto rbView = m_Scene.GetRegistry().view<RigidbodyComponent, TransformComponent>();
	for (auto e : rbView)
	{
		auto& rb = rbView.get<RigidbodyComponent>(e);
		if (rb.RuntimeBodyID.IsInvalid()) continue;

		if (isPlayMode && rb.bodyType == Physics::MotionType::DYNAMIC)
			continue;

		const auto& transform = rbView.get<TransformComponent>(e);
		const glm::vec3 worldPos = transform.GetWorldPosition();
		const glm::quat worldRot = transform.GetWorldRotation();

		const bool posChanged = !glm::all(glm::epsilonEqual(worldPos, rb.currentPosition, 0.0001f));
		const bool rotChanged = std::abs(glm::dot(worldRot, rb.currentRotation)) < 0.9999f;
		if (!posChanged && !rotChanged)
			continue;

		BodyInterface().SetPositionAndRotation(
			rb.RuntimeBodyID,
			math::ToJoltRVec3(worldPos),
			math::ToJoltQuat(worldRot),
			JPH::EActivation::Activate
		);
		rb.currentPosition = worldPos;
		rb.currentRotation = worldRot;
	}

	auto cbView = m_Scene.GetRegistry().view<CharacterBodyComponent, TransformComponent>();
	for (auto e : cbView)
	{
		auto& cb = cbView.get<CharacterBodyComponent>(e);
		if (!cb.character) continue;

		const auto& transform = cbView.get<TransformComponent>(e);
		const glm::vec3 worldPos = transform.GetWorldPosition();
		const glm::quat worldRot = transform.GetWorldRotation();

		const bool posChanged = !glm::all(glm::epsilonEqual(worldPos, cb.currentPosition, 0.0001f));
		const bool rotChanged = std::abs(glm::dot(worldRot, cb.currentRotation)) < 0.9999f;
		if (!posChanged && !rotChanged)
			continue;

		if (posChanged)
		{
			cb.character->SetPosition(math::ToJoltRVec3(worldPos));
			cb.currentPosition = worldPos;
		}
		if (rotChanged)
		{
			cb.character->SetRotation(math::ToJoltQuat(worldRot));
			cb.currentRotation = worldRot;
		}
	}
}

void PhysicsSystem::SyncTransforms()
{
	SyncBodyTransforms();
	SyncCharacterTransforms();
}

void rv::PhysicsSystem::SyncBodyTransforms()
{
	auto view = m_Scene.GetRegistry().view<RigidbodyComponent, TransformComponent, SceneTreeComponent>();
	for (auto e : view)
	{
		auto& rb = view.get<RigidbodyComponent>(e);
		if (rb.bodyType == Physics::MotionType::STATIC) continue;

		rb.previousPosition = rb.currentPosition;
		rb.previousRotation = rb.currentRotation;

		rb.currentPosition = math::FromJoltRVec3(BodyInterface().GetPosition(rb.RuntimeBodyID));
		rb.currentRotation = math::FromJoltQuat(BodyInterface().GetRotation(rb.RuntimeBodyID));
	}
}

void rv::PhysicsSystem::SyncCharacterTransforms()
{
	auto view = m_Scene.GetRegistry().view<CharacterBodyComponent, TransformComponent>();
	for (auto& e : view)
	{
		auto& cb = view.get<CharacterBodyComponent>(e);
		if (!cb.character) continue;

		cb.previousPosition = cb.currentPosition;
		cb.previousRotation = cb.currentRotation;

		cb.currentPosition = math::FromJoltRVec3(cb.character->GetPosition());
		cb.currentRotation = math::FromJoltQuat(cb.character->GetRotation());
	}
}

JPH::BodyCreationSettings PhysicsSystem::BuildBodyCreationSettings(RigidbodyComponent& rbComp, TransformComponent& tComp)
{
	JPH::BodyCreationSettings settings;
	JPH::EMotionType motionType = JPH::EMotionType::Dynamic;
	JPH::ObjectLayer layer = Physics::Layers::MOVING;

	if (rbComp.bodyType == Physics::MotionType::STATIC) {
		motionType = JPH::EMotionType::Static;
		layer = Physics::Layers::NON_MOVING;
	}
	else if (rbComp.bodyType == Physics::MotionType::KINEMATIC) {
		motionType = JPH::EMotionType::Kinematic;
	}

	settings.mPosition = math::ToJoltRVec3(tComp.GetWorldPosition());
	settings.mRotation = math::ToJoltQuat(tComp.GetWorldRotation());
	settings.mMotionType = motionType;
	settings.mObjectLayer = layer;

	settings.mFriction = rbComp.friction;
	settings.mRestitution = rbComp.restitution;
	settings.mLinearDamping = rbComp.linearDamping;
	settings.mAngularDamping = rbComp.angularDamping;
	settings.mGravityFactor = rbComp.gravityFactor;
	settings.mIsSensor = rbComp.isSensor;

	if (!rbComp.autoCalculateMass)
	{
		settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
		settings.mMassPropertiesOverride.mMass = rbComp.mass;
	}
	//TODO: override both mass and innertia for bodies with mesh colliders

	settings.mMaxLinearVelocity = rbComp.maxLinearVelocity;
	settings.mMaxAngularVelocity = rbComp.maxAngularVelocity;

	settings.mAllowSleeping = rbComp.allowSleep;

	if (!rbComp.isSensor)
		settings.mCollideKinematicVsNonDynamic = true;

	JPH::EAllowedDOFs dofs = JPH::EAllowedDOFs::None;

	if (!rbComp.lockRotationX) dofs = dofs | JPH::EAllowedDOFs::RotationX;
	if (!rbComp.lockRotationY) dofs = dofs | JPH::EAllowedDOFs::RotationY;
	if (!rbComp.lockRotationZ) dofs = dofs | JPH::EAllowedDOFs::RotationZ;
	if (!rbComp.lockTranslationX) dofs = dofs | JPH::EAllowedDOFs::TranslationX;
	if (!rbComp.lockTranslationY) dofs = dofs | JPH::EAllowedDOFs::TranslationY;
	if (!rbComp.lockTranslationZ) dofs = dofs | JPH::EAllowedDOFs::TranslationZ;
	settings.mAllowedDOFs = dofs;

	if (rbComp.useCCD) {
		settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
	}
	return settings;
}

JPH::Ref<JPH::CharacterVirtualSettings> rv::PhysicsSystem::BuildCharacterBodyCreationSettings(CharacterBodyComponent& cbComp, TransformComponent& tComp)
{
	JPH::Ref<JPH::CharacterVirtualSettings> settings = new JPH::CharacterVirtualSettings();
	settings->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -1.0e10f);
	settings->mMass = cbComp.mass;
	settings->mMaxStrength = cbComp.maxStrength;
	settings->mShapeOffset = math::ToJoltVec3(cbComp.shapeOffset);
	settings->mPredictiveContactDistance = cbComp.predictiveContactDistance;
	settings->mMaxSlopeAngle = JPH::DegreesToRadians(cbComp.maxSlopeAngle);
	return settings;
}

void rv::PhysicsSystem::UpdateCharacters(float dt)
{
	auto cbView = m_Scene.GetRegistry().view<CharacterBodyComponent>();
	for (auto& e : cbView)
	{
		if (!m_Scene.IsEntityActive(e)) continue;

		auto& cb = m_Scene.GetComponent<CharacterBodyComponent>(e);
		if (!cb.character) continue;

		cb.character->UpdateGroundVelocity();

		JPH::Vec3 up = cb.character->GetUp();
		JPH::Vec3 gravity = -up * m_PhysicsSystem.GetGravity().Length();

		if (cb.stopOnSlopes && cb.character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround)
		{
			JPH::Vec3 vel = cb.character->GetLinearVelocity();
			float vertVel = vel.Dot(up);
			if (vertVel <= 0.01f)
			{
				if (vertVel < 0.0f)
				{
					vel -= up * vertVel;
					cb.character->SetLinearVelocity(vel);
				}
				gravity = JPH::Vec3::sZero();
			}
		}

		JPH::CharacterVirtual::ExtendedUpdateSettings updateSettings;
		updateSettings.mStickToFloorStepDown = { 0.0f,-0.3,0.0 };
		updateSettings.mWalkStairsStepUp = { 0.0f,0.2,0.0 };

		cb.character->ExtendedUpdate(
			dt,
			gravity,
			updateSettings,
			m_PhysicsSystem.GetDefaultBroadPhaseLayerFilter(Physics::Layers::MOVING),
			m_PhysicsSystem.GetDefaultLayerFilter(Physics::Layers::MOVING),
			{},
			{},
			m_TempAllocator
		);

	}
}

void PhysicsSystem::InvalidateEntityConstraints(entt::registry& reg, entt::entity e)
{
	if (auto* c = reg.try_get<PhysicsConstraintComponent>(e))
	{
		Physics::ConstraintBuilder::RemoveConstraintComponent(m_PhysicsSystem, *c);
		c->SetDirty();
	}

	if (auto* uuidComp = reg.try_get<UUIDComponent>(e))
	{
		auto view = reg.view<PhysicsConstraintComponent>();
		for (auto other : view)
		{
			auto& otherComp = view.get<PhysicsConstraintComponent>(other);
			if (otherComp.connectedEntityUUID == uuidComp->uuid)
			{
				Physics::ConstraintBuilder::RemoveConstraintComponent(m_PhysicsSystem, otherComp);
				otherComp.SetDirty();
			}
		}
	}
}

void PhysicsSystem::OnRigidbodyDestroyed(entt::registry& reg, entt::entity e)
{
	m_ColliderHierarchyCache.erase(e);
	InvalidateEntityConstraints(reg, e);

	auto& rb = reg.get<RigidbodyComponent>(e);
	if (rb.RuntimeBodyID.IsInvalid()) return;

	Physics::UserData* data = reinterpret_cast<Physics::UserData*>(BodyInterface().GetUserData(rb.RuntimeBodyID));
	m_UserDataPool.Free(data);

	BodyInterface().RemoveBody(rb.RuntimeBodyID);
	BodyInterface().DestroyBody(rb.RuntimeBodyID);
}

void PhysicsSystem::OnCharacterBodyDestroyed(entt::registry& reg, entt::entity e)
{
	m_ColliderHierarchyCache.erase(e);
	InvalidateEntityConstraints(reg, e);

	auto& cb = reg.get<CharacterBodyComponent>(e);
	if (!cb.character) return;

	Physics::UserData* data = reinterpret_cast<Physics::UserData*>(cb.character->GetUserData());
	m_UserDataPool.Free(data);
	m_CharacterVsCharacterCollision.Remove(cb.character);

	cb.character = nullptr;
}

void PhysicsSystem::OnConstraintDestroyed(entt::registry& reg, entt::entity e)
{
	if (reg.valid(e))
	{
		if (auto* comp = reg.try_get<PhysicsConstraintComponent>(e))
		{
			Physics::ConstraintBuilder::RemoveConstraintComponent(m_PhysicsSystem, *comp);
		}
	}
}

void PhysicsSystem::OnShapeChanged(entt::registry& reg, entt::entity e)
{
	entt::entity bodyEntity = FindAttachedBodyEntity(reg, e);
	if (bodyEntity != entt::null)
	{
		if (auto* rb = reg.try_get<RigidbodyComponent>(bodyEntity))
			rb->SetShapeDirty();

		if (auto* cb = reg.try_get<CharacterBodyComponent>(bodyEntity))
			cb->SetShapeDirty();
	}
}

namespace {

template<typename... Ts>
bool IsAnyDirtyImpl(entt::registry& reg, entt::entity e)
{
	bool dirty = false;
	((([&]() {
		if (!dirty)
		{
			if (auto* c = reg.try_get<Ts>(e))
				dirty = c->IsDirty();
		}
	})()), ...);
	return dirty;
}

template<typename... Ts>
void ClearDirtyImpl(entt::registry& reg, entt::entity e)
{
	(([&]() {
		if (auto* c = reg.try_get<Ts>(e))
			c->ClearDirty();
	}()), ...);
}

} // namespace

bool PhysicsSystem::IsAnyColliderDirty(entt::entity e)
{
	return IsAnyDirtyImpl<
		BoxColliderComponent,
		SphereColliderComponent,
		CapsuleColliderComponent,
		CylinderColliderComponent,
		MeshColliderComponent,
		ConvexHullColliderComponent>(m_Scene.GetRegistry(), e);
}

void PhysicsSystem::ClearColliderDirtyFlags(entt::entity e)
{
	ClearDirtyImpl<
		BoxColliderComponent,
		SphereColliderComponent,
		CapsuleColliderComponent,
		CylinderColliderComponent,
		MeshColliderComponent,
		ConvexHullColliderComponent>(m_Scene.GetRegistry(), e);
}

bool PhysicsSystem::HasAnyCollider(entt::registry& reg, entt::entity e)
{
	if (e == entt::null || !reg.valid(e)) return false;
	return reg.any_of<
		BoxColliderComponent,
		SphereColliderComponent,
		CapsuleColliderComponent,
		CylinderColliderComponent,
		MeshColliderComponent,
		ConvexHullColliderComponent
	>(e);
}

entt::entity PhysicsSystem::FindAttachedBodyEntity(entt::registry& reg, entt::entity e)
{
	entt::entity current = e;
	while (current != entt::null && reg.valid(current))
	{
		if (reg.any_of<RigidbodyComponent, CharacterBodyComponent>(current))
			return current;

		if (!reg.any_of<SceneTreeComponent>(current))
			break;

		current = reg.get<SceneTreeComponent>(current).parent;
	}
	return entt::null;
}

bool PhysicsSystem::IsAnyColliderInHierarchyDirtyImpl(entt::registry& reg, entt::entity root, entt::entity curr)
{
	if (curr == entt::null || !reg.valid(curr))
		return false;

	if (curr != root && reg.any_of<RigidbodyComponent, CharacterBodyComponent>(curr))
		return false;

	if (IsAnyColliderDirty(curr))
		return true;

	if (auto* tree = reg.try_get<SceneTreeComponent>(curr))
	{
		for (entt::entity child : tree->children)
		{
			if (IsAnyColliderInHierarchyDirtyImpl(reg, root, child))
				return true;
		}
	}

	return false;
}

bool PhysicsSystem::IsAnyColliderInHierarchyDirty(entt::entity root)
{
	auto& reg = m_Scene.GetRegistry();
	return IsAnyColliderInHierarchyDirtyImpl(reg, root, root);
}

void PhysicsSystem::ClearColliderDirtyFlagsInHierarchyImpl(entt::registry& reg, entt::entity root, entt::entity curr)
{
	if (curr == entt::null || !reg.valid(curr))
		return;

	if (curr != root && reg.any_of<RigidbodyComponent, CharacterBodyComponent>(curr))
		return;

	ClearColliderDirtyFlags(curr);

	if (auto* tree = reg.try_get<SceneTreeComponent>(curr))
	{
		for (entt::entity child : tree->children)
		{
			ClearColliderDirtyFlagsInHierarchyImpl(reg, root, child);
		}
	}
}

void PhysicsSystem::ClearColliderDirtyFlagsInHierarchy(entt::entity root)
{
	auto& reg = m_Scene.GetRegistry();
	ClearColliderDirtyFlagsInHierarchyImpl(reg, root, root);
}

void PhysicsSystem::GatherColliderSnapshots(
	entt::registry& reg,
	entt::entity root,
	entt::entity curr,
	const glm::vec3& rootWorldPos,
	const glm::quat& invRootRot,
	std::vector<ColliderTransformSnapshot>& out)
{
	if (curr == entt::null || !reg.valid(curr))
		return;

	if (curr != root && !m_Scene.IsEntityActive(curr))
		return;

	if (HasAnyCollider(reg, curr))
	{
		auto& currTransform = reg.get<TransformComponent>(curr);
		const glm::vec3 currWorldPos = currTransform.GetWorldPosition();
		const glm::quat currWorldRot = currTransform.GetWorldRotation();
		const glm::vec3 currWorldScale = currTransform.GetWorldScale();

		ColliderTransformSnapshot snap;
		snap.entity = curr;
		snap.relPos = invRootRot * (currWorldPos - rootWorldPos);
		snap.relRot = invRootRot * currWorldRot;
		snap.relScale = currWorldScale;
		out.push_back(snap);
	}

	if (auto* tree = reg.try_get<SceneTreeComponent>(curr))
	{
		for (entt::entity child : tree->children)
		{
			if (child == entt::null || !reg.valid(child))
				continue;

			if (reg.any_of<RigidbodyComponent, CharacterBodyComponent>(child))
				continue;

			GatherColliderSnapshots(reg, root, child, rootWorldPos, invRootRot, out);
		}
	}
}

bool PhysicsSystem::CheckAndUpdateHierarchyTransformsDirty(entt::entity root, bool isCharacter)
{
	auto& reg = m_Scene.GetRegistry();
	if (root == entt::null || !reg.valid(root)) return false;

	auto& rootTransform = reg.get<TransformComponent>(root);
	const glm::vec3 rootWorldPos = rootTransform.GetWorldPosition();
	const glm::quat rootWorldRot = rootTransform.GetWorldRotation();
	const glm::vec3 rootWorldScale = rootTransform.GetWorldScale();
	const glm::quat invRootRot = glm::inverse(rootWorldRot);

	m_ScratchSnapshots.clear();
	GatherColliderSnapshots(reg, root, root, rootWorldPos, invRootRot, m_ScratchSnapshots);

	bool changed = false;

	glm::vec3& scaleCache = isCharacter
		? reg.get<CharacterBodyComponent>(root).worldScaleCache
		: reg.get<RigidbodyComponent>(root).worldScaleCache;

	if (!glm::all(glm::epsilonEqual(rootWorldScale, scaleCache, 0.0001f)))
	{
		scaleCache = rootWorldScale;
		changed = true;
	}

	auto it = m_ColliderHierarchyCache.find(root);
	if (it == m_ColliderHierarchyCache.end())
	{
		m_ColliderHierarchyCache[root] = m_ScratchSnapshots;
		return changed;
	}

	const auto& cached = it->second;

	if (cached.size() != m_ScratchSnapshots.size())
	{
		changed = true;
	}
	else
	{
		for (size_t i = 0; i < cached.size(); ++i)
		{
			if (cached[i].entity != m_ScratchSnapshots[i].entity ||
				!glm::all(glm::epsilonEqual(cached[i].relPos, m_ScratchSnapshots[i].relPos, 0.0001f)) ||
				!glm::all(glm::epsilonEqual(cached[i].relScale, m_ScratchSnapshots[i].relScale, 0.0001f)) ||
				std::abs(glm::dot(cached[i].relRot, m_ScratchSnapshots[i].relRot)) < 0.9999f)
			{
				changed = true;
				break;
			}
		}
	}

	if (changed)
	{
		it->second = m_ScratchSnapshots;
		if (isCharacter)
		{
			auto& cb = reg.get<CharacterBodyComponent>(root);
			cb.SetShapeDirty();
		}
		else
		{
			auto& rb = reg.get<RigidbodyComponent>(root);
			rb.SetShapeDirty();
		}
		return true;
	}

	return false;
}


void PhysicsSystem::OnTerrainColliderDestroyed(entt::registry& reg, entt::entity e)
{
	if (reg.valid(e))
	{
		if (auto* tc = reg.try_get<TerrainColliderComponent>(e))
		{
			Physics::TerrainPhysicsBuilder::DestroyTerrainColliderBodies(m_PhysicsSystem, m_UserDataPool, *tc);
		}
	}
}

void PhysicsSystem::OnTerrainComponentDestroyed(entt::registry& reg, entt::entity e)
{
	if (reg.valid(e))
	{
		if (auto* tc = reg.try_get<TerrainColliderComponent>(e))
		{
			Physics::TerrainPhysicsBuilder::DestroyTerrainColliderBodies(m_PhysicsSystem, m_UserDataPool, *tc);
		}
	}
}

void PhysicsSystem::BuildTerrainBodies()
{
	Physics::TerrainPhysicsBuilder::BuildTerrainBodies(m_Scene, m_PhysicsSystem, m_TempAllocator, m_ShapeBuilder, m_UserDataPool);
}
