#include "rvelapch.h"
#include "PhysicsSystem.h"
#include <Jolt/Jolt.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include "Layers.h"
#include <array>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <cstdarg>
#include <thread>
#include <functional>
#include <chrono>
#include "Scene/Scene.h"
#include <Scene/Components/RigidbodyComponent.h>
#include <Scene/Components/CharacterBodyComponent.h>
#include <Scene/Components/ColliderComponents.h>
#include <Scene/Components/SceneTreeComponent.h>
#include <Scene/Components/TagComponent.h>
#include <Scene/Components/PhysicsConstraintComponent.h>
#include <Scene/Components/TerrainComponent.h>
#include <Scene/Components/TerrainColliderComponent.h>
#include <Scene/Components/UUIDComponent.h>

#include "Math/RvelaMath.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/PrefabAsset.h"
#include "Asset/Types/MeshAsset.h"
#include <nlohmann/json.hpp>
#include <glm/gtx/component_wise.hpp>
#include "ShapeBuilder.h"
#include "UserData.h"
#include "Utils/ProjectManager.h"

#include "Renderer/DebugRenderer.h"

JPH_SUPPRESS_WARNINGS

using namespace rv;

PhysicsSystem::PhysicsSystem(Scene& scene) :
	m_Scene(scene),
	m_TempAllocator(10 * 1024 * 1024),
	m_JobSystem(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, std::thread::hardware_concurrency() - 1)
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
			Physics::UserData* data = reinterpret_cast<Physics::UserData*>(BodyInterface().GetUserData(rb.RuntimeBodyID));
			delete data;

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
			Physics::UserData* data = reinterpret_cast<Physics::UserData*>(cb.character->GetUserData());
			delete data;
			cb.character = nullptr;
		}
	}

	auto tcView = m_Scene.GetRegistry().view<TerrainColliderComponent>();
	for (auto e : tcView)
	{
		DestroyTerrainColliderBodies(tcView.get<TerrainColliderComponent>(e));
	}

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
		m_PhysicsWorld.RemoveConstraintComponent(comp);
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
	BuildRigidbodies();
	BuildCharacterBodies();
	BuildTerrainBodies();
	BuildConstraints();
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
			m_PhysicsWorld.BuildConstraintComponent(reg, e, comp);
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

void PhysicsSystem::BuildRigidbodies()
{
	auto rbView = m_Scene.GetRegistry().view<RigidbodyComponent>();
	for (auto& e : rbView)
	{
		if (!m_Scene.IsEntityActive(e)) continue;

		auto& rb = m_Scene.GetComponent<RigidbodyComponent>(e);
		if (!rb.RuntimeBodyID.IsInvalid()) continue;

		auto& transform = m_Scene.GetComponent<TransformComponent>(e);
		JPH::BodyCreationSettings settings = BuildBodyCreationSettings(rb, transform);

		Physics::UserData* data = new Physics::UserData{};
		data->filter = rb.collisionFilter;
		data->entity = e;
		settings.mUserData =(JPH::uint64)data;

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
}

void PhysicsSystem::BuildCharacterBodies()
{
	auto cbView = m_Scene.GetRegistry().view<CharacterBodyComponent>();
	for (auto& e : cbView)
	{
		if (!m_Scene.IsEntityActive(e)) continue;

		auto& cb = m_Scene.GetComponent<CharacterBodyComponent>(e);
		if (cb.character) continue;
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

		Physics::UserData* data = new Physics::UserData{};
		data->filter = cb.collisionFilter;
		data->entity = e;
		cb.character->SetUserData((JPH::uint64)data);

		cb.character->SetListener(&m_CharacterContactListener);
		cb.currentPosition = math::FromJoltRVec3(cb.character->GetPosition());
		cb.currentRotation = math::FromJoltQuat(cb.character->GetRotation());
		cb.previousPosition = cb.currentPosition;
		cb.previousRotation = cb.currentRotation;
		cb.interpolationReady = true;

		cb.worldScaleCache = transform.GetWorldScale();

		CheckAndUpdateHierarchyTransformsDirty(e, true);
	}
}

void PhysicsSystem::SyncBodiesFromTransforms()
{
	bool isPlayMode = m_Scene.GetState() == SceneState::PLAY;

	auto rbView = m_Scene.GetRegistry().view<RigidbodyComponent, TransformComponent>();
	for (auto e : rbView)
	{
		auto& rb = m_Scene.GetComponent<RigidbodyComponent>(e);
		if (rb.RuntimeBodyID.IsInvalid()) continue;

		if (isPlayMode && rb.bodyType == Physics::MotionType::DYNAMIC)
			continue;

		auto& transform = m_Scene.GetComponent<TransformComponent>(e);

		// if (isPlayMode && !transform.IsDirty()) continue; 

		BodyInterface().SetPositionAndRotation(
			rb.RuntimeBodyID,
			math::ToJoltRVec3(transform.GetWorldPosition()),
			math::ToJoltQuat(transform.GetWorldRotation()),
			JPH::EActivation::Activate
		);
	}

	auto cbView = m_Scene.GetRegistry().view<CharacterBodyComponent, TransformComponent>();
	for (auto e : cbView)
	{
		auto& cb = m_Scene.GetComponent<CharacterBodyComponent>(e);
		if (!cb.character) continue;

		auto& transform = m_Scene.GetComponent<TransformComponent>(e);

		// if (isPlayMode && !transform.IsDirty()) continue;

		cb.character->SetPosition(math::ToJoltRVec3(transform.GetWorldPosition()));
		cb.character->SetRotation(math::ToJoltQuat(transform.GetWorldRotation()));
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

void PhysicsSystem::OnRigidbodyDestroyed(entt::registry& reg, entt::entity e)
{
	m_ColliderHierarchyCache.erase(e);

	if (auto* c = reg.try_get<PhysicsConstraintComponent>(e))
	{
		m_PhysicsWorld.RemoveConstraintComponent(*c);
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
				m_PhysicsWorld.RemoveConstraintComponent(otherComp);
				otherComp.SetDirty();
			}
		}
	}

	auto& rb = reg.get<RigidbodyComponent>(e);
	if (rb.RuntimeBodyID.IsInvalid()) return;

	Physics::UserData* data = reinterpret_cast<Physics::UserData*>(BodyInterface().GetUserData(rb.RuntimeBodyID));
	delete data;

	BodyInterface().RemoveBody(rb.RuntimeBodyID);
	BodyInterface().DestroyBody(rb.RuntimeBodyID);
}

void PhysicsSystem::OnCharacterBodyDestroyed(entt::registry& reg, entt::entity e)
{
	m_ColliderHierarchyCache.erase(e);

	if (auto* c = reg.try_get<PhysicsConstraintComponent>(e))
	{
		m_PhysicsWorld.RemoveConstraintComponent(*c);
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
				m_PhysicsWorld.RemoveConstraintComponent(otherComp);
				otherComp.SetDirty();
			}
		}
	}

	auto& cb = reg.get<CharacterBodyComponent>(e);
	if (!cb.character) return;

	Physics::UserData* data = reinterpret_cast<Physics::UserData*>(cb.character->GetUserData());
	delete data;

	cb.character = nullptr;
}

void PhysicsSystem::OnConstraintDestroyed(entt::registry& reg, entt::entity e)
{
	if (reg.valid(e))
	{
		if (auto* comp = reg.try_get<PhysicsConstraintComponent>(e))
		{
			m_PhysicsWorld.RemoveConstraintComponent(*comp);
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

bool PhysicsSystem::IsAnyColliderDirty(entt::entity e)
{
	auto& reg = m_Scene.GetRegistry();
	if (auto* c = reg.try_get<BoxColliderComponent>(e))        if (c->IsDirty()) return true;
	if (auto* c = reg.try_get<SphereColliderComponent>(e))     if (c->IsDirty()) return true;
	if (auto* c = reg.try_get<CapsuleColliderComponent>(e))    if (c->IsDirty()) return true;
	if (auto* c = reg.try_get<CylinderColliderComponent>(e))   if (c->IsDirty()) return true;
	if (auto* c = reg.try_get<MeshColliderComponent>(e))       if (c->IsDirty()) return true;
	if (auto* c = reg.try_get<ConvexHullColliderComponent>(e)) if (c->IsDirty()) return true;
	return false;
}

void PhysicsSystem::ClearColliderDirtyFlags(entt::entity e)
{
	auto& reg = m_Scene.GetRegistry();
	if (auto* c = reg.try_get<BoxColliderComponent>(e))			 c->ClearDirty();
	if (auto* c = reg.try_get<SphereColliderComponent>(e))		 c->ClearDirty();
	if (auto* c = reg.try_get<CapsuleColliderComponent>(e))		 c->ClearDirty();
	if (auto* c = reg.try_get<CylinderColliderComponent>(e))	 c->ClearDirty();
	if (auto* c = reg.try_get<MeshColliderComponent>(e))		 c->ClearDirty();
	if (auto* c = reg.try_get<ConvexHullColliderComponent>(e))	 c->ClearDirty();
}

void PhysicsSystem::CheckAndUpdateScaleDirty(entt::entity e, glm::vec3& scaleCache,bool isCharacter)
{
	const glm::vec3 worldScale = m_Scene.GetRegistry().get<TransformComponent>(e).GetWorldScale();
	if (glm::all(glm::epsilonEqual(worldScale, scaleCache, 0.0001f))) return;

	scaleCache = worldScale;

	if (isCharacter)
	{
		auto& cb = m_Scene.GetRegistry().get<CharacterBodyComponent>(e);
		cb.SetShapeDirty();
	}
	else
	{
		auto& rb = m_Scene.GetRegistry().get<RigidbodyComponent>(e);
		rb.SetShapeDirty();
	}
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

bool PhysicsSystem::IsAnyColliderInHierarchyDirty(entt::entity root)
{
	auto& reg = m_Scene.GetRegistry();
	if (root == entt::null || !reg.valid(root)) return false;

	bool anyDirty = false;
	std::function<void(entt::entity)> check = [&](entt::entity curr)
	{
		if (anyDirty || curr == entt::null || !reg.valid(curr))
			return;

		if (curr != root && reg.any_of<RigidbodyComponent, CharacterBodyComponent>(curr))
			return;

		if (IsAnyColliderDirty(curr))
		{
			anyDirty = true;
			return;
		}

		if (reg.any_of<SceneTreeComponent>(curr))
		{
			for (entt::entity child : reg.get<SceneTreeComponent>(curr).children)
			{
				check(child);
			}
		}
	};

	check(root);
	return anyDirty;
}

void PhysicsSystem::ClearColliderDirtyFlagsInHierarchy(entt::entity root)
{
	auto& reg = m_Scene.GetRegistry();
	if (root == entt::null || !reg.valid(root)) return;

	std::function<void(entt::entity)> clear = [&](entt::entity curr)
	{
		if (curr == entt::null || !reg.valid(curr))
			return;

		if (curr != root && reg.any_of<RigidbodyComponent, CharacterBodyComponent>(curr))
			return;

		ClearColliderDirtyFlags(curr);

		if (reg.any_of<SceneTreeComponent>(curr))
		{
			for (entt::entity child : reg.get<SceneTreeComponent>(curr).children)
			{
				clear(child);
			}
		}
	};

	clear(root);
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

	std::vector<ColliderTransformSnapshot> currentSnapshots;

	std::function<void(entt::entity)> gather = [&](entt::entity curr)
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
			currentSnapshots.push_back(snap);
		}

		if (reg.any_of<SceneTreeComponent>(curr))
		{
			for (entt::entity child : reg.get<SceneTreeComponent>(curr).children)
			{
				if (child == entt::null || !reg.valid(child))
					continue;

				if (reg.any_of<RigidbodyComponent, CharacterBodyComponent>(child))
					continue;

				gather(child);
			}
		}
	};

	gather(root);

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
		m_ColliderHierarchyCache[root] = std::move(currentSnapshots);
		return changed;
	}

	const auto& cached = it->second;

	if (cached.size() != currentSnapshots.size())
	{
		changed = true;
	}
	else
	{
		for (size_t i = 0; i < cached.size(); ++i)
		{
			if (cached[i].entity != currentSnapshots[i].entity ||
				!glm::all(glm::epsilonEqual(cached[i].relPos, currentSnapshots[i].relPos, 0.0001f)) ||
				!glm::all(glm::epsilonEqual(cached[i].relScale, currentSnapshots[i].relScale, 0.0001f)) ||
				std::abs(glm::dot(cached[i].relRot, currentSnapshots[i].relRot)) < 0.9999f)
			{
				changed = true;
				break;
			}
		}
	}

	if (changed)
	{
		m_ColliderHierarchyCache[root] = std::move(currentSnapshots);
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


void PhysicsSystem::DestroyTerrainColliderBodies(TerrainColliderComponent& tc)
{
	if (!tc.runtimeBodyID.IsInvalid())
	{
		Physics::UserData* data = reinterpret_cast<Physics::UserData*>(BodyInterface().GetUserData(tc.runtimeBodyID));
		delete data;
		BodyInterface().RemoveBody(tc.runtimeBodyID);
		BodyInterface().DestroyBody(tc.runtimeBodyID);
		tc.runtimeBodyID = JPH::BodyID();
	}

	for (JPH::BodyID treeBody : tc.runtimeTreeBodyIDs)
	{
		if (!treeBody.IsInvalid())
		{
			Physics::UserData* data = reinterpret_cast<Physics::UserData*>(BodyInterface().GetUserData(treeBody));
			delete data;
			BodyInterface().RemoveBody(treeBody);
			BodyInterface().DestroyBody(treeBody);
		}
	}
	tc.runtimeTreeBodyIDs.clear();
	tc.builtAssetUUID = AssetUUID::Invalid();
}

void PhysicsSystem::OnTerrainColliderDestroyed(entt::registry& reg, entt::entity e)
{
	if (reg.valid(e))
	{
		if (auto* tc = reg.try_get<TerrainColliderComponent>(e))
		{
			DestroyTerrainColliderBodies(*tc);
		}
	}
}

void PhysicsSystem::OnTerrainComponentDestroyed(entt::registry& reg, entt::entity e)
{
	if (reg.valid(e))
	{
		if (auto* tc = reg.try_get<TerrainColliderComponent>(e))
		{
			DestroyTerrainColliderBodies(*tc);
		}
	}
}

namespace {

struct ProtoColliderPart
{
	JPH::ShapeRefC baseShape;
	glm::vec3 localOffset{ 0.0f };
	glm::quat localRot{ 1.0f, 0.0f, 0.0f, 0.0f };
	glm::vec3 localScale{ 1.0f };
};

void DecomposeMatrixTRS(const glm::mat4& m, glm::vec3& outPos, glm::quat& outRot, glm::vec3& outScale)
{
	outPos = glm::vec3(m[3]);
	glm::vec3 col0(m[0]);
	glm::vec3 col1(m[1]);
	glm::vec3 col2(m[2]);

	float sx = glm::length(col0);
	float sy = glm::length(col1);
	float sz = glm::length(col2);

	glm::mat3 rotM(1.0f);
	if (sx > 1e-6f) rotM[0] = col0 / sx;
	if (sy > 1e-6f) rotM[1] = col1 / sy;
	if (sz > 1e-6f) rotM[2] = col2 / sz;

	if (glm::determinant(rotM) < 0.0f)
	{
		rotM[0] = -rotM[0];
		sx = -sx;
	}

	outScale = glm::vec3(sx, sy, sz);
	outRot = glm::normalize(glm::quat_cast(rotM));
}

void AppendPartShape(
	std::vector<ProtoColliderPart>& out,
	const JPH::ShapeSettings::ShapeResult& shapeRes,
	const glm::vec3& entityPos,
	const glm::quat& entityRot,
	const glm::vec3& entityScale,
	const glm::vec3& compOffset)
{
	if (!shapeRes.IsValid())
		return;

	ProtoColliderPart part;
	part.baseShape = shapeRes.Get();
	part.localOffset = entityPos + (entityRot * (entityScale * compOffset));
	part.localRot = entityRot;
	part.localScale = entityScale;
	out.push_back(std::move(part));
}

std::vector<ProtoColliderPart> BuildPrototypeColliderParts(const TerrainTreePrototype& proto)
{
	std::vector<ProtoColliderPart> parts;
	if (!proto.hasCollider || proto.colliderMode == TerrainTreeColliderMode::None)
		return parts;

	if (proto.colliderMode == TerrainTreeColliderMode::Capsule)
	{
		const float radius = std::clamp(proto.colliderRadius, 0.05f, 500.0f);
		const float halfHeight = std::clamp(proto.colliderHalfHeight, 0.05f, 500.0f);
		JPH::CapsuleShapeSettings capSettings(halfHeight, radius);
		auto res = capSettings.Create();
		if (res.IsValid())
		{
			ProtoColliderPart part;
			part.baseShape = res.Get();
			part.localOffset = proto.colliderOffset;
			parts.push_back(std::move(part));
		}
		return parts;
	}

	if (!proto.prefabUUID.IsValid())
		return parts;

	Ref<PrefabAsset> prefab = AssetManager::Get().GetAsset<PrefabAsset>(proto.prefabUUID);
	if (!prefab || !prefab->IsValid())
		return parts;

	nlohmann::json root = nlohmann::json::parse(prefab->GetJSON(), nullptr, false);
	if (root.is_discarded() || !root.contains("Entities") || !root["Entities"].is_array())
		return parts;

	const auto& entities = root["Entities"];
	const size_t count = entities.size();
	std::unordered_map<uint64_t, size_t> uuidToIdx;
	uuidToIdx.reserve(count);
	for (size_t i = 0; i < count; ++i)
	{
		uint64_t id = entities[i].value<uint64_t>("UUID", 0ULL);
		if (id != 0)
			uuidToIdx[id] = i;
	}

	std::vector<glm::mat4> worldLocal(count, glm::mat4(1.0f));
	std::vector<bool> worldActive(count, true);
	std::vector<uint8_t> state(count, 0);

	auto solve = [&](auto& self, size_t idx) -> void
	{
		if (state[idx] == 2)
			return;
		if (state[idx] == 1)
		{
			state[idx] = 2;
			return;
		}
		state[idx] = 1;

		const auto& ej = entities[idx];
		uint64_t parentUUID = ej.value<uint64_t>("ParentUUID", 0ULL);
		auto pit = (parentUUID != 0) ? uuidToIdx.find(parentUUID) : uuidToIdx.end();
		bool hasParent = (pit != uuidToIdx.end());

		TransformComponent tc;
		if (ej.contains("Transform") && ej["Transform"].is_object())
			tc.Deserialize(ej["Transform"]);
		if (!hasParent)
			tc.SetPosition(glm::vec3(0.0f));

		bool selfActive = ej.value("IsActive", true);
		if (hasParent)
		{
			size_t pIdx = pit->second;
			self(self, pIdx);
			worldActive[idx] = selfActive && worldActive[pIdx];
			worldLocal[idx] = worldLocal[pIdx] * tc.GetLocalMatrix();
		}
		else
		{
			worldActive[idx] = selfActive;
			worldLocal[idx] = tc.GetLocalMatrix();
		}
		state[idx] = 2;
	};

	for (size_t i = 0; i < count; ++i)
		solve(solve, i);

	for (size_t i = 0; i < count; ++i)
	{
		if (!worldActive[i])
			continue;

		const auto& ej = entities[i];
		glm::vec3 entPos(0.0f), entScale(1.0f);
		glm::quat entRot(1.0f, 0.0f, 0.0f, 0.0f);
		DecomposeMatrixTRS(worldLocal[i], entPos, entRot, entScale);

		if (ej.contains("BoxColliderComponent") && ej["BoxColliderComponent"].is_object())
		{
			BoxColliderComponent comp;
			comp.Deserialize(ej["BoxColliderComponent"]);
			glm::vec3 halfExt = glm::max(glm::abs(comp.GetSize()), glm::vec3(0.001f));
			JPH::BoxShapeSettings s(math::ToJoltVec3(halfExt));
			AppendPartShape(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
		}

		if (ej.contains("SphereColliderComponent") && ej["SphereColliderComponent"].is_object())
		{
			SphereColliderComponent comp;
			comp.Deserialize(ej["SphereColliderComponent"]);
			JPH::SphereShapeSettings s(std::max(comp.GetRadius(), 0.01f));
			AppendPartShape(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
		}

		if (ej.contains("CapsuleColliderComponent") && ej["CapsuleColliderComponent"].is_object())
		{
			CapsuleColliderComponent comp;
			comp.Deserialize(ej["CapsuleColliderComponent"]);
			JPH::CapsuleShapeSettings s(std::max(comp.GetHalfHeight(), 0.01f), std::max(comp.GetRadius(), 0.01f));
			AppendPartShape(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
		}

		if (ej.contains("CylinderColliderComponent") && ej["CylinderColliderComponent"].is_object())
		{
			CylinderColliderComponent comp;
			comp.Deserialize(ej["CylinderColliderComponent"]);
			JPH::CylinderShapeSettings s(std::max(comp.GetHalfHeight(), 0.01f), std::max(comp.GetRadius(), 0.01f));
			AppendPartShape(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
		}

		const bool needsMesh =
			(ej.contains("ConvexHullColliderComponent") && ej["ConvexHullColliderComponent"].is_object()) ||
			(ej.contains("MeshColliderComponent") && ej["MeshColliderComponent"].is_object());
		if (needsMesh && ej.contains("Mesh") && ej["Mesh"].is_object() &&
		    ej["Mesh"].contains("mesh") && ej["Mesh"]["mesh"].is_string())
		{
			AssetUUID meshUUID = AssetUUID::FromString(ej["Mesh"]["mesh"].get<std::string>());
			Ref<MeshAsset> mesh = meshUUID.IsValid() ? AssetManager::Get().GetAsset<MeshAsset>(meshUUID) : nullptr;
			if (mesh && mesh->IsValid())
			{
				const auto verts = mesh->GetVertices();

				if (ej.contains("ConvexHullColliderComponent") && ej["ConvexHullColliderComponent"].is_object() && verts.size() >= 3)
				{
					ConvexHullColliderComponent comp;
					comp.Deserialize(ej["ConvexHullColliderComponent"]);
					JPH::Array<JPH::Vec3> points;
					points.reserve(verts.size());
					for (const auto& v : verts)
						points.push_back(math::ToJoltVec3(v.position));

					JPH::ConvexHullShapeSettings s(points);
					s.mMaxConvexRadius = std::max(0.0f, comp.GetMaxConvexRadius());
					AppendPartShape(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
				}

				if (ej.contains("MeshColliderComponent") && ej["MeshColliderComponent"].is_object())
				{
					const auto indices = mesh->GetIndices();
					if (indices.size() >= 3)
					{
						MeshColliderComponent comp;
						comp.Deserialize(ej["MeshColliderComponent"]);

						JPH::Array<JPH::Float3> joltVertices;
						joltVertices.reserve(verts.size());
						for (const auto& v : verts)
							joltVertices.push_back(JPH::Float3(v.position.x, v.position.y, v.position.z));

						JPH::Array<JPH::IndexedTriangle> joltTriangles;
						joltTriangles.reserve(indices.size() / 3);
						for (size_t k = 0; k + 2 < indices.size(); k += 3)
							joltTriangles.push_back(JPH::IndexedTriangle(indices[k], indices[k + 1], indices[k + 2]));

						JPH::MeshShapeSettings s;
						s.mTriangleVertices = std::move(joltVertices);
						s.mIndexedTriangles = std::move(joltTriangles);
						s.mActiveEdgeCosThresholdAngle = comp.GetActiveEdgeTresholdAngle();
						s.mMaxTrianglesPerLeaf = std::max(1, comp.GetMaxTrianglesPerLeaf());
						AppendPartShape(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
					}
				}
			}
		}
	}

	return parts;
}

} // namespace

void PhysicsSystem::RebuildTerrainTreeBodies(entt::entity e, TerrainColliderComponent& tc, const TransformComponent& transform, const TerrainAsset& asset)
{
	const bool hadExistingBodies = !tc.runtimeTreeBodyIDs.empty();
	for (JPH::BodyID treeBody : tc.runtimeTreeBodyIDs)
	{
		if (!treeBody.IsInvalid())
		{
			Physics::UserData* data = reinterpret_cast<Physics::UserData*>(BodyInterface().GetUserData(treeBody));
			delete data;
			BodyInterface().RemoveBody(treeBody);
			BodyInterface().DestroyBody(treeBody);
		}
	}
	tc.runtimeTreeBodyIDs.clear();

	if (!tc.includeTreeColliders)
	{
		if (hadExistingBodies)
			m_PhysicsSystem.OptimizeBroadPhase();
		return;
	}

	const auto& protos = asset.GetTreePrototypes();
	const auto& instances = asset.GetTreeInstances();
	if (protos.empty() || instances.empty())
	{
		if (hadExistingBodies)
			m_PhysicsSystem.OptimizeBroadPhase();
		return;
	}

	std::vector<std::vector<ProtoColliderPart>> protoParts(protos.size());
	bool anyColliderProto = false;
	for (size_t p = 0; p < protos.size(); ++p)
	{
		protoParts[p] = BuildPrototypeColliderParts(protos[p]);
		if (!protoParts[p].empty())
			anyColliderProto = true;
	}

	if (!anyColliderProto)
	{
		if (hadExistingBodies)
			m_PhysicsSystem.OptimizeBroadPhase();
		return;
	}

	const glm::mat4 worldMat = transform.GetWorldMatrix();
	const glm::quat worldRot = transform.GetWorldRotation();
	const glm::vec3 worldScale = glm::abs(transform.GetWorldScale());
	const float maxH = asset.GetMaxHeight();

	constexpr uint32_t CHUNKS_PER_SIDE = 8;
	struct ChunkEntry
	{
		JPH::ShapeRefC shape;
		glm::vec3 worldPos{ 0.0f };
		glm::quat worldRot{ 1.0f, 0.0f, 0.0f, 0.0f };
	};
	struct ChunkBucket
	{
		std::vector<ChunkEntry> entries;
		glm::vec3 centerSum{ 0.0f };
	};
	std::array<ChunkBucket, CHUNKS_PER_SIDE * CHUNKS_PER_SIDE> buckets{};

	for (const auto& inst : instances)
	{
		if (inst.prototypeIndex >= protos.size())
			continue;
		const auto& parts = protoParts[inst.prototypeIndex];
		if (parts.empty())
			continue;
		if (!std::isfinite(inst.normalizedXZ.x) || !std::isfinite(inst.normalizedXZ.y) ||
		    !std::isfinite(inst.scale) || !std::isfinite(inst.rotationY) || !std::isfinite(inst.verticalOffset))
		{
			continue;
		}
		if (inst.scale <= 0.001f)
			continue;

		const float u = std::clamp(inst.normalizedXZ.x, 0.0f, 1.0f);
		const float v = std::clamp(inst.normalizedXZ.y, 0.0f, 1.0f);
		if (asset.IsHoleAtUV(u, v))
			continue;

		const auto& proto = protos[inst.prototypeIndex];
		glm::vec2 localXZ = asset.UVToLocalXZ(u, v);
		float localY = asset.SampleNormalizedHeight(u, v) * maxH + inst.verticalOffset;
		if (!std::isfinite(localXZ.x) || !std::isfinite(localXZ.y) || !std::isfinite(localY))
			continue;

		glm::quat localTreeRot(1.0f, 0.0f, 0.0f, 0.0f);
		if (proto.alignToNormal)
		{
			glm::vec3 up = asset.GetLocalNormalAt(localXZ.x, localXZ.y);
			glm::vec3 refAxis = std::abs(up.z) < 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
			glm::vec3 right = glm::normalize(glm::cross(refAxis, up));
			glm::vec3 fwd = glm::cross(up, right);
			glm::mat3 alignM(right, up, fwd);
			localTreeRot = glm::quat_cast(alignM);
		}
		localTreeRot = localTreeRot * glm::angleAxis(inst.rotationY, glm::vec3(0.0f, 1.0f, 0.0f));

		uint32_t cx = std::min(static_cast<uint32_t>(u * static_cast<float>(CHUNKS_PER_SIDE)), CHUNKS_PER_SIDE - 1);
		uint32_t cz = std::min(static_cast<uint32_t>(v * static_cast<float>(CHUNKS_PER_SIDE)), CHUNKS_PER_SIDE - 1);
		auto& bucket = buckets[static_cast<size_t>(cz) * CHUNKS_PER_SIDE + cx];

		for (const auto& part : parts)
		{
			glm::vec3 totalScale = glm::clamp(glm::abs(part.localScale * inst.scale * worldScale), glm::vec3(0.01f), glm::vec3(500.0f));
			JPH::ShapeRefC finalShape = part.baseShape;
			if (!glm::all(glm::epsilonEqual(totalScale, glm::vec3(1.0f), 1e-4f)))
			{
				JPH::Vec3 jScale = part.baseShape->MakeScaleValid(math::ToJoltVec3(totalScale));
				if ((jScale - JPH::Vec3::sReplicate(1.0f)).LengthSq() > 1e-8f)
				{
					auto scaledRes = part.baseShape->ScaleShape(jScale);
					if (scaledRes.IsValid())
						finalShape = scaledRes.Get();
				}
			}

			glm::vec3 localPartPos = glm::vec3(localXZ.x, localY, localXZ.y) + (localTreeRot * (part.localOffset * inst.scale));
			glm::vec3 worldPos = glm::vec3(worldMat * glm::vec4(localPartPos, 1.0f));
			if (!std::isfinite(worldPos.x) || !std::isfinite(worldPos.y) || !std::isfinite(worldPos.z))
				continue;

			glm::quat finalRot = glm::normalize(worldRot * localTreeRot * part.localRot);
			bucket.entries.push_back({ finalShape, worldPos, finalRot });
			bucket.centerSum += worldPos;
		}
	}

	for (const auto& bucket : buckets)
	{
		if (bucket.entries.empty())
			continue;

		const glm::vec3 chunkOrigin = bucket.centerSum / static_cast<float>(bucket.entries.size());
		JPH::StaticCompoundShapeSettings compoundSettings;
		for (const auto& entry : bucket.entries)
		{
			compoundSettings.AddShape(
				math::ToJoltVec3(entry.worldPos - chunkOrigin),
				math::ToJoltQuat(entry.worldRot),
				entry.shape.GetPtr()
			);
		}

		auto compoundRes = compoundSettings.Create();
		if (!compoundRes.IsValid())
			continue;

		JPH::BodyCreationSettings bcs(
			compoundRes.Get(),
			math::ToJoltRVec3(chunkOrigin),
			JPH::Quat::sIdentity(),
			JPH::EMotionType::Static,
			Physics::Layers::NON_MOVING
		);
		bcs.mFriction = tc.friction;
		bcs.mRestitution = tc.restitution;

		Physics::UserData* data = new Physics::UserData{};
		data->filter = tc.collisionFilter;
		data->entity = e;
		bcs.mUserData = reinterpret_cast<JPH::uint64>(data);

		JPH::BodyID chunkBodyID = BodyInterface().CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
		if (!chunkBodyID.IsInvalid())
			tc.runtimeTreeBodyIDs.push_back(chunkBodyID);
		else
			delete data;
	}

	if (hadExistingBodies || !tc.runtimeTreeBodyIDs.empty())
		m_PhysicsSystem.OptimizeBroadPhase();
}

void PhysicsSystem::BuildTerrainBodies()
{
	auto& reg = m_Scene.GetRegistry();
	auto view = reg.view<TerrainColliderComponent>();

	for (auto e : view)
	{
		auto& tc = view.get<TerrainColliderComponent>(e);

		if (!m_Scene.IsEntityActive(e) || !reg.all_of<TransformComponent, TerrainComponent>(e))
		{
			DestroyTerrainColliderBodies(tc);
			continue;
		}

		auto& transform = reg.get<TransformComponent>(e);
		auto& terrain = reg.get<TerrainComponent>(e);
		Ref<TerrainAsset> asset = terrain.GetTerrainAsset();
		if (!asset || !asset->IsValid())
		{
			DestroyTerrainColliderBodies(tc);
			continue;
		}

		const glm::vec3 worldPos = transform.GetWorldPosition();
		const glm::quat worldRot = transform.GetWorldRotation();
		const glm::vec3 worldScale = transform.GetWorldScale();

		const uint32_t N = asset->GetHeightResolution();
		const uint32_t quads = asset->GetQuadCountPerSide();
		const float scaledW = std::max(0.01f, std::abs(asset->GetWorldWidth() * worldScale.x));
		const float scaledL = std::max(0.01f, std::abs(asset->GetWorldLength() * worldScale.z));
		const float scaledMaxH = std::max(0.01f, std::abs(asset->GetMaxHeight() * worldScale.y));

		bool scaleChanged = !glm::all(glm::epsilonEqual(worldScale, tc.cachedWorldScale, 0.0001f));
		bool poseChanged = !glm::all(glm::epsilonEqual(worldPos, tc.cachedWorldPos, 0.0001f)) ||
		                   std::abs(glm::dot(worldRot, tc.cachedWorldRot)) < 0.9999f;

		bool structuralRebuild = (tc.runtimeBodyID.IsInvalid() && !tc.builtAssetUUID.IsValid()) ||
		                         tc.IsDirty() ||
		                         scaleChanged ||
		                         tc.builtAssetUUID != asset->GetUUID() ||
		                         tc.builtHeightResolution != N ||
		                         std::abs(tc.builtWorldWidth - asset->GetWorldWidth()) > 0.0001f ||
		                         std::abs(tc.builtWorldLength - asset->GetWorldLength()) > 0.0001f ||
		                         std::abs(tc.builtMaxHeight - asset->GetMaxHeight()) > 0.0001f;

		if (structuralRebuild)
		{
			DestroyTerrainColliderBodies(tc);

			const uint32_t joltN = (N > 2) ? (N - 1) : 4;
			JPH::HeightFieldShapeSettings hfSettings;
			hfSettings.mOffset = JPH::Vec3(-0.5f * scaledW, 0.0f, -0.5f * scaledL);
			hfSettings.mScale = JPH::Vec3(scaledW / static_cast<float>(joltN - 1), 1.0f, scaledL / static_cast<float>(joltN - 1));
			hfSettings.mSampleCount = joltN;
			hfSettings.mBlockSize = 2;
			hfSettings.mBitsPerSample = 8;
			hfSettings.mMinHeightValue = 0.0f;
			hfSettings.mMaxHeightValue = scaledMaxH;
			hfSettings.mHeightSamples.resize(static_cast<size_t>(joltN) * joltN);

			const float invJoltMax = 1.0f / static_cast<float>(joltN - 1);
			for (uint32_t z = 0; z < joltN; ++z)
			{
				const float v = static_cast<float>(z) * invJoltMax;
				for (uint32_t x = 0; x < joltN; ++x)
				{
					const float u = static_cast<float>(x) * invJoltMax;
					size_t idx = static_cast<size_t>(z) * joltN + x;
					if (asset->IsHoleAtUV(u, v))
						hfSettings.mHeightSamples[idx] = JPH::HeightFieldShapeConstants::cNoCollisionValue;
					else
						hfSettings.mHeightSamples[idx] = std::clamp(asset->SampleNormalizedHeight(u, v), 0.0f, 1.0f) * scaledMaxH;
				}
			}

			auto shapeResult = hfSettings.Create();
			if (!shapeResult.IsValid())
			{
				LOG_ERROR("PhysicsSystem::BuildTerrainBodies: Failed to create HeightFieldShape: {}", shapeResult.GetError().c_str());
				tc.builtAssetUUID = asset->GetUUID();
				tc.builtHeightResolution = N;
				tc.builtWorldWidth = asset->GetWorldWidth();
				tc.builtWorldLength = asset->GetWorldLength();
				tc.builtMaxHeight = asset->GetMaxHeight();
				tc.cachedWorldScale = worldScale;
				tc.ClearDirty();
				continue;
			}

			JPH::BodyCreationSettings bcs(
				shapeResult.Get(),
				math::ToJoltRVec3(worldPos),
				math::ToJoltQuat(worldRot),
				JPH::EMotionType::Static,
				Physics::Layers::NON_MOVING
			);
			bcs.mFriction = tc.friction;
			bcs.mRestitution = tc.restitution;

			Physics::UserData* data = new Physics::UserData{};
			data->filter = tc.collisionFilter;
			data->entity = e;
			bcs.mUserData = reinterpret_cast<JPH::uint64>(data);

			tc.runtimeBodyID = BodyInterface().CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
			if (tc.runtimeBodyID.IsInvalid())
			{
				delete data;
				tc.builtAssetUUID = asset->GetUUID();
				tc.builtHeightResolution = N;
				tc.builtWorldWidth = asset->GetWorldWidth();
				tc.builtWorldLength = asset->GetWorldLength();
				tc.builtMaxHeight = asset->GetMaxHeight();
				tc.cachedWorldScale = worldScale;
				tc.ClearDirty();
				continue;
			}

			RebuildTerrainTreeBodies(e, tc, transform, *asset);

			tc.builtAssetUUID = asset->GetUUID();
			tc.builtHeightResolution = N;
			tc.builtWorldWidth = asset->GetWorldWidth();
			tc.builtWorldLength = asset->GetWorldLength();
			tc.builtMaxHeight = asset->GetMaxHeight();
			tc.builtHeightRevision = asset->GetHeightRevision();
			tc.builtHoleRevision = asset->GetHoleRevision();
			tc.builtTreeRevision = asset->GetTreeRevision();
			tc.cachedWorldPos = worldPos;
			tc.cachedWorldRot = worldRot;
			tc.cachedWorldScale = worldScale;
			asset->ClearPhysicsHeightDirtyRect();
			tc.ClearDirty();
			continue;
		}

		if (tc.runtimeBodyID.IsInvalid())
			continue;

		if (poseChanged)
		{
			BodyInterface().SetPositionAndRotation(
				tc.runtimeBodyID,
				math::ToJoltRVec3(worldPos),
				math::ToJoltQuat(worldRot),
				JPH::EActivation::DontActivate
			);
			tc.cachedWorldPos = worldPos;
			tc.cachedWorldRot = worldRot;
			RebuildTerrainTreeBodies(e, tc, transform, *asset);
			tc.builtTreeRevision = asset->GetTreeRevision();
		}

		bool heightsOrHolesChanged = (tc.builtHeightRevision != asset->GetHeightRevision()) ||
		                             (tc.builtHoleRevision != asset->GetHoleRevision());
		if (heightsOrHolesChanged)
		{
			JPH::ShapeRefC currentShape = BodyInterface().GetShape(tc.runtimeBodyID);
			if (currentShape && currentShape->GetSubType() == JPH::EShapeSubType::HeightField)
			{
				const auto* hfShape = static_cast<const JPH::HeightFieldShape*>(currentShape.GetPtr());
				JPH::Ref<JPH::HeightFieldShape> cloned = hfShape->Clone();
				const uint32_t blockSize = cloned->GetBlockSize();
				const uint32_t shapeSampleCount = cloned->GetSampleCount();

				TerrainDirtyRect dirty = asset->GetPhysicsHeightDirtyRect();
				const float scaleToJolt = static_cast<float>(shapeSampleCount - 1) / static_cast<float>(std::max(1u, N - 1));
				uint32_t jMinX = dirty.valid ? static_cast<uint32_t>(std::floor(std::max(0.0f, static_cast<float>(dirty.minX) * scaleToJolt - 1.0f))) : 0;
				uint32_t jMinZ = dirty.valid ? static_cast<uint32_t>(std::floor(std::max(0.0f, static_cast<float>(dirty.minZ) * scaleToJolt - 1.0f))) : 0;
				uint32_t jMaxX = dirty.valid ? std::min(shapeSampleCount - 1, static_cast<uint32_t>(std::ceil(static_cast<float>(dirty.maxX) * scaleToJolt + 1.0f))) : (shapeSampleCount - 1);
				uint32_t jMaxZ = dirty.valid ? std::min(shapeSampleCount - 1, static_cast<uint32_t>(std::ceil(static_cast<float>(dirty.maxZ) * scaleToJolt + 1.0f))) : (shapeSampleCount - 1);

				uint32_t bx = (jMinX / blockSize) * blockSize;
				uint32_t bz = (jMinZ / blockSize) * blockSize;
				uint32_t endX = std::min(shapeSampleCount, ((jMaxX + blockSize) / blockSize) * blockSize);
				uint32_t endZ = std::min(shapeSampleCount, ((jMaxZ + blockSize) / blockSize) * blockSize);
				uint32_t bw = endX > bx ? (endX - bx) : 0;
				uint32_t bh = endZ > bz ? (endZ - bz) : 0;

				if (bw >= blockSize && bh >= blockSize)
				{
					std::vector<float> subSamples(static_cast<size_t>(bw) * bh, JPH::HeightFieldShapeConstants::cNoCollisionValue);
					const float invJoltMax = 1.0f / static_cast<float>(shapeSampleCount - 1);

					for (uint32_t dz = 0; dz < bh; ++dz)
					{
						uint32_t gz = bz + dz;
						if (gz >= shapeSampleCount)
							continue;
						const float v = static_cast<float>(gz) * invJoltMax;
						for (uint32_t dx = 0; dx < bw; ++dx)
						{
							uint32_t gx = bx + dx;
							if (gx >= shapeSampleCount)
								continue;
							const float u = static_cast<float>(gx) * invJoltMax;
							if (!asset->IsHoleAtUV(u, v))
							{
								subSamples[static_cast<size_t>(dz) * bw + dx] =
									std::clamp(asset->SampleNormalizedHeight(u, v), 0.0f, 1.0f) * scaledMaxH;
							}
						}
					}

					cloned->SetHeights(bx, bz, bw, bh, subSamples.data(), static_cast<intptr_t>(bw), m_TempAllocator);
					BodyInterface().SetShape(tc.runtimeBodyID, cloned.GetPtr(), false, JPH::EActivation::Activate);
				}
			}

			if (!asset->GetTreeInstances().empty() && tc.includeTreeColliders)
			{
				RebuildTerrainTreeBodies(e, tc, transform, *asset);
				tc.builtTreeRevision = asset->GetTreeRevision();
			}

			tc.builtHeightRevision = asset->GetHeightRevision();
			tc.builtHoleRevision = asset->GetHoleRevision();
			asset->ClearPhysicsHeightDirtyRect();
		}
		else if (tc.builtTreeRevision != asset->GetTreeRevision())
		{
			RebuildTerrainTreeBodies(e, tc, transform, *asset);
			tc.builtTreeRevision = asset->GetTreeRevision();
		}
	}
}
