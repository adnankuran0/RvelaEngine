#include "rvelapch.h"
#include "PhysicsWorld.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include "Math/JoltMath.h"
#include "UserData.h"

#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/ConeConstraint.h>

#include <algorithm>
#include <cmath>

using namespace rv::Physics;

// Rigidbody API

void PhysicsWorld::SetPosition(RigidbodyComponent* comp, const glm::vec3& position)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetPosition(comp->RuntimeBodyID, math::ToJoltRVec3(position), JPH::EActivation::Activate);
	comp->previousPosition = position;
	comp->currentPosition = position;
}

void PhysicsWorld::SetRotation(RigidbodyComponent* comp, const glm::quat& rotation)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetRotation(comp->RuntimeBodyID, math::ToJoltQuat(rotation), JPH::EActivation::Activate);
	comp->previousRotation = rotation;
	comp->currentRotation = rotation;
}

void PhysicsWorld::MoveKinematic(RigidbodyComponent* comp, 
	const glm::vec3& targetPosition, const glm::quat& targetRotation, float dt)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	JPH::EMotionType type = BodyInterface().GetMotionType(comp->RuntimeBodyID);
	if (type != JPH::EMotionType::Kinematic) return;

	BodyInterface().MoveKinematic(comp->RuntimeBodyID, 
		math::ToJoltRVec3(targetPosition), 
		math::ToJoltQuat(targetRotation), dt);
}

void PhysicsWorld::SetMotionType(RigidbodyComponent* comp, MotionType motionType)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetMotionType(comp->RuntimeBodyID, 
		static_cast<JPH::EMotionType>(static_cast<int>(motionType)), 
		JPH::EActivation::Activate);
}

MotionType PhysicsWorld::GetMotionType(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return MotionType::STATIC;

	return static_cast<MotionType>(static_cast<int>(BodyInterface().GetMotionType(comp->RuntimeBodyID)));
}

void PhysicsWorld::AddForce(RigidbodyComponent* comp, const glm::vec3& force)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().AddForce(comp->RuntimeBodyID, math::ToJoltVec3(force));
}

void PhysicsWorld::AddImpulse(RigidbodyComponent* comp, const glm::vec3& impulse)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().AddImpulse(comp->RuntimeBodyID, math::ToJoltVec3(impulse));
}

void PhysicsWorld::AddTorque(RigidbodyComponent* comp, const glm::vec3& torque)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().AddTorque(comp->RuntimeBodyID, math::ToJoltVec3(torque));
}

void PhysicsWorld::AddAngularImpulse(RigidbodyComponent* comp, const glm::vec3& angularImpulse)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().AddAngularImpulse(comp->RuntimeBodyID, math::ToJoltVec3(angularImpulse));
}

void PhysicsWorld::AddLinearVelocity(RigidbodyComponent* comp, const glm::vec3& linearVelocity)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().AddLinearVelocity(comp->RuntimeBodyID, math::ToJoltVec3(linearVelocity));
}

void PhysicsWorld::SetLinearVelocity(RigidbodyComponent* comp, const glm::vec3& linearVelocity)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetLinearVelocity(comp->RuntimeBodyID, math::ToJoltVec3(linearVelocity));
}

glm::vec3 PhysicsWorld::GetLinearVelocity(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return glm::vec3(0.0f);

	return math::FromJoltVec3(BodyInterface().GetLinearVelocity(comp->RuntimeBodyID));
}

void PhysicsWorld::SetMaxLinearVelocity(RigidbodyComponent* comp, float maxLinearVelocity)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetMaxLinearVelocity(comp->RuntimeBodyID, maxLinearVelocity);
}

float PhysicsWorld::GetMaxLinearVelocity(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return 0.0f;

	return BodyInterface().GetMaxLinearVelocity(comp->RuntimeBodyID);
}

void PhysicsWorld::SetAngularVelocity(RigidbodyComponent* comp, const glm::vec3& angularVelociry)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetAngularVelocity(comp->RuntimeBodyID, math::ToJoltVec3(angularVelociry));
}

glm::vec3 PhysicsWorld::GetAngularVelocity(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return glm::vec3(0.0f);

	return math::FromJoltVec3(BodyInterface().GetAngularVelocity(comp->RuntimeBodyID));
}

void PhysicsWorld::SetMaxAngularVelocity(RigidbodyComponent* comp, float maxAngularVelocityInRadians)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetMaxAngularVelocity(comp->RuntimeBodyID, maxAngularVelocityInRadians);
}

float PhysicsWorld::GetMaxAngularVelocity(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return 0.0f;

	return BodyInterface().GetMaxAngularVelocity(comp->RuntimeBodyID);
}

glm::vec3 PhysicsWorld::GetCenterOfMassPosition(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return glm::vec3(0.0f);

	return math::FromJoltVec3(BodyInterface().GetCenterOfMassPosition(comp->RuntimeBodyID));
}

void PhysicsWorld::SetFriction(RigidbodyComponent* comp, float friction)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetFriction(comp->RuntimeBodyID, friction);
}

float PhysicsWorld::GetFriction(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return 0.0f;

	return BodyInterface().GetFriction(comp->RuntimeBodyID);
}

void PhysicsWorld::SetGravityFactor(RigidbodyComponent* comp, float gravityFactor)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetGravityFactor(comp->RuntimeBodyID, gravityFactor);
}

float PhysicsWorld::GetGravityFactor(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return 0.0f;

	return BodyInterface().GetGravityFactor(comp->RuntimeBodyID);
}

void PhysicsWorld::SetRestitution(RigidbodyComponent* comp, float restitution)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetRestitution(comp->RuntimeBodyID, restitution);
}

float PhysicsWorld::GetRestitution(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return 0.0f;

	return BodyInterface().GetRestitution(comp->RuntimeBodyID);
}

void PhysicsWorld::SetIsSensor(RigidbodyComponent* comp, bool isSensor)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return;

	BodyInterface().SetIsSensor(comp->RuntimeBodyID, isSensor);
}

bool PhysicsWorld::IsSensor(RigidbodyComponent* comp)
{
	if (!comp || comp->RuntimeBodyID.IsInvalid()) return false;

	return BodyInterface().IsSensor(comp->RuntimeBodyID);
}

// CharacterBody API

bool PhysicsWorld::IsCharacterGrounded(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return false;

	return comp->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
}

bool PhysicsWorld::IsCharacterOnSteepGround(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return false;

	return comp->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnSteepGround;
}

bool PhysicsWorld::IsCharacterInAir(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return false;

	return comp->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::InAir;
}

bool PhysicsWorld::IsCharacterNotSupported(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return false;

	return comp->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::NotSupported;
}

glm::vec3 PhysicsWorld::GetCharacterPosition(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::vec3(0.0f);

	return math::FromJoltVec3(comp->character->GetPosition());
}

void PhysicsWorld::SetCharacterPosition(CharacterBodyComponent* comp, const glm::vec3& position)
{
	if (!comp || !comp->character) return;

	comp->character->SetPosition(math::ToJoltRVec3(position));
	comp->previousPosition = position;
	comp->currentPosition = position;
}

glm::quat PhysicsWorld::GetCharacterRotation(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

	return math::FromJoltQuat(comp->character->GetRotation());
}

void PhysicsWorld::SetCharacterRotation(CharacterBodyComponent* comp, const glm::quat& rotation)
{
	if (!comp || !comp->character) return;

	comp->character->SetRotation(math::ToJoltQuat(rotation));
	comp->previousRotation = rotation;
	comp->currentRotation = rotation;
}

glm::vec3 PhysicsWorld::GetCharacterCenterOfMassPosition(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::vec3(0.0f);

	return math::FromJoltVec3(comp->character->GetCenterOfMassPosition());
}

glm::vec3 PhysicsWorld::GetCharacterLinearVelocity(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::vec3(0.0f);

	return math::FromJoltVec3(comp->character->GetLinearVelocity());
}

void PhysicsWorld::SetCharacterLinearVelocity(CharacterBodyComponent* comp, const glm::vec3& velocity)
{
	if (!comp || !comp->character) return;

	comp->character->SetLinearVelocity(math::ToJoltVec3(velocity));
}

glm::vec3 PhysicsWorld::GetCharacterUp(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::vec3(0.0f, 1.0f, 0.0f);

	return math::FromJoltVec3(comp->character->GetUp());
}

void PhysicsWorld::SetCharacterUp(CharacterBodyComponent* comp, const glm::vec3& up)
{
	if (!comp || !comp->character) return;

	comp->character->SetUp(math::ToJoltVec3(up));
}

float PhysicsWorld::GetCharacterMaxSlopeAngle(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return 0.0f;

	return std::acos(std::clamp(comp->character->GetCosMaxSlopeAngle(), -1.0f, 1.0f));
}

void PhysicsWorld::SetCharacterMaxSlopeAngle(CharacterBodyComponent* comp, float angleInRadians)
{
	if (!comp || !comp->character) return;

	comp->character->SetMaxSlopeAngle(angleInRadians);
}

glm::vec3 PhysicsWorld::GetCharacterGroundNormal(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::vec3(0.0f, 1.0f, 0.0f);

	return math::FromJoltVec3(comp->character->GetGroundNormal());
}

glm::vec3 PhysicsWorld::GetCharacterGroundVelocity(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::vec3(0.0f);

	return math::FromJoltVec3(comp->character->GetGroundVelocity());
}

glm::vec3 PhysicsWorld::GetCharacterGroundPosition(CharacterBodyComponent* comp)
{
	if (!comp || !comp->character) return glm::vec3(0.0f);

	return math::FromJoltVec3(comp->character->GetGroundPosition());
}

namespace {

class IgnoredEntitiesBodyFilter final : public JPH::BodyFilter
{
public:
	explicit IgnoredEntitiesBodyFilter(const std::vector<entt::entity>& ignored)
		: m_Ignored(ignored) {}

	bool ShouldCollideLocked(const JPH::Body& inBody) const override
	{
		if (m_Ignored.empty())
			return true;

		auto* ud = reinterpret_cast<const UserData*>(inBody.GetUserData());
		if (!ud)
			return true;

		return std::find(m_Ignored.begin(), m_Ignored.end(), ud->entity) == m_Ignored.end();
	}

private:
	const std::vector<entt::entity>& m_Ignored;
};

class ClosestValidRayCollector final : public JPH::CastRayCollector
{
public:
	explicit ClosestValidRayCollector(bool hitInside)
		: m_HitInside(hitInside) {}

	void AddHit(const JPH::RayCastResult& inResult) override
	{
		if (!m_HitInside && inResult.mFraction <= 0.0001f)
			return;

		if (!m_HasHit || inResult.mFraction < m_Hit.mFraction)
		{
			m_Hit = inResult;
			m_HasHit = true;
			UpdateEarlyOutFraction(inResult.mFraction);
		}
	}

	bool HadHit() const { return m_HasHit; }
	const JPH::RayCastResult& GetHit() const { return m_Hit; }

private:
	bool m_HitInside = false;
	bool m_HasHit = false;
	JPH::RayCastResult m_Hit;
};

class ClosestValidShapeCollector final : public JPH::CastShapeCollector
{
public:
	explicit ClosestValidShapeCollector(bool hitInside)
		: m_HitInside(hitInside) {}

	void AddHit(const JPH::ShapeCastResult& inResult) override
	{
		if (!m_HitInside && inResult.mFraction <= 0.0001f)
			return;

		if (!m_HasHit || inResult.mFraction < m_Hit.mFraction)
		{
			m_Hit = inResult;
			m_HasHit = true;
			UpdateEarlyOutFraction(inResult.mFraction);
		}
	}

	bool HadHit() const { return m_HasHit; }
	const JPH::ShapeCastResult& GetHit() const { return m_Hit; }

private:
	bool m_HitInside = false;
	bool m_HasHit = false;
	JPH::ShapeCastResult m_Hit;
};

RaycastResult BuildRaycastResult(
	const JPH::Body& body,
	const JPH::RRayCast& ray,
	const JPH::RayCastResult& hit,
	float maxDistance)
{
	RaycastResult res;
	res.hit = true;
	res.fraction = hit.mFraction;
	res.distance = hit.mFraction * maxDistance;
	JPH::RVec3 hitPoint = ray.mOrigin + ray.mDirection * hit.mFraction;
	res.point = rv::math::FromJoltRVec3(hitPoint);
	res.normal = rv::math::FromJoltVec3(body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, hitPoint));
	auto* ud = reinterpret_cast<const UserData*>(body.GetUserData());
	res.entity = ud ? ud->entity : entt::null;
	res.bodyId = hit.mBodyID.GetIndexAndSequenceNumber();
	return res;
}

ShapeCastResult BuildShapeCastResult(
	const JPH::Body& body,
	const JPH::ShapeCastResult& hit,
	float maxDistance)
{
	ShapeCastResult res;
	res.hit = true;
	res.fraction = hit.mFraction;
	res.distance = hit.mFraction * maxDistance;
	res.point = rv::math::FromJoltVec3(hit.mContactPointOn2);
	res.bodyId = hit.mBodyID2.GetIndexAndSequenceNumber();
	auto* ud = reinterpret_cast<const UserData*>(body.GetUserData());
	res.entity = ud ? ud->entity : entt::null;

	JPH::Vec3 normal = body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, rv::math::ToJoltRVec3(res.point));
	res.normal = rv::math::FromJoltVec3(normal);
	if (glm::dot(res.normal, res.normal) < 0.0001f)
	{
		res.normal = rv::math::FromJoltVec3(-hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY()));
	}
	return res;
}

} // namespace

// Advanced Raycast API

RaycastResult PhysicsWorld::Raycast(const glm::vec3& rayOrigin,
	const glm::vec3& rayDirection,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	RaycastOptions options;
	options.origin = rayOrigin;
	options.direction = rayDirection;
	options.maxDistance = maxDistance;
	options.hitInside = hitInside;
	options.ignoredEntities = ignoredEntities;
	return Raycast(options);
}

RaycastResult PhysicsWorld::Raycast(const RaycastOptions& options)
{
	RaycastResult result;
	if (!m_PhysicsSystem || options.maxDistance <= 0.0f) return result;

	float len = glm::length(options.direction);
	if (len < 0.0001f) return result;
	glm::vec3 dir = options.direction / len;

	JPH::RRayCast ray(
		math::ToJoltRVec3(options.origin),
		math::ToJoltVec3(dir * options.maxDistance)
	);

	ClosestValidRayCollector collector(options.hitInside);
	JPH::RayCastSettings settings;
	settings.mTreatConvexAsSolid = options.hitInside;
	IgnoredEntitiesBodyFilter bodyFilter(options.ignoredEntities);

	m_PhysicsSystem->GetNarrowPhaseQuery().CastRay(ray, settings, collector, {}, {}, bodyFilter);

	if (!collector.HadHit())
		return result;

	const JPH::RayCastResult& bestHit = collector.GetHit();
	const JPH::BodyLockRead lock(m_PhysicsSystem->GetBodyLockInterface(), bestHit.mBodyID);
	if (lock.Succeeded())
	{
		result = BuildRaycastResult(lock.GetBody(), ray, bestHit, options.maxDistance);
	}

	return result;
}

std::vector<RaycastResult> PhysicsWorld::RaycastAll(const glm::vec3& rayOrigin,
	const glm::vec3& rayDirection,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	RaycastOptions options;
	options.origin = rayOrigin;
	options.direction = rayDirection;
	options.maxDistance = maxDistance;
	options.hitInside = hitInside;
	options.ignoredEntities = ignoredEntities;
	return RaycastAll(options);
}

std::vector<RaycastResult> PhysicsWorld::RaycastAll(const RaycastOptions& options)
{
	std::vector<RaycastResult> results;
	if (!m_PhysicsSystem || options.maxDistance <= 0.0f) return results;

	float len = glm::length(options.direction);
	if (len < 0.0001f) return results;
	glm::vec3 dir = options.direction / len;

	JPH::RRayCast ray(
		math::ToJoltRVec3(options.origin),
		math::ToJoltVec3(dir * options.maxDistance)
	);

	JPH::AllHitCollisionCollector<JPH::CastRayCollector> collector;
	JPH::RayCastSettings settings;
	settings.mTreatConvexAsSolid = options.hitInside;
	IgnoredEntitiesBodyFilter bodyFilter(options.ignoredEntities);

	m_PhysicsSystem->GetNarrowPhaseQuery().CastRay(ray, settings, collector, {}, {}, bodyFilter);

	if (!collector.HadHit())
		return results;

	auto& hits = collector.mHits;
	std::sort(hits.begin(), hits.end(), [](const JPH::RayCastResult& a, const JPH::RayCastResult& b) {
		return a.mFraction < b.mFraction;
	});

	results.reserve(hits.size());
	for (const auto& hit : hits)
	{
		if (!options.hitInside && hit.mFraction <= 0.0001f) continue;

		const JPH::BodyLockRead lock(m_PhysicsSystem->GetBodyLockInterface(), hit.mBodyID);
		if (!lock.Succeeded()) continue;

		results.push_back(BuildRaycastResult(lock.GetBody(), ray, hit, options.maxDistance));
	}

	return results;
}

// Shapecast API

ShapeCastResult PhysicsWorld::CastShape(const JPH::Shape* shape,
	const glm::vec3& start,
	const glm::quat& rotation,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	ShapeCastResult result;
	if (!m_PhysicsSystem || !shape || maxDistance <= 0.0f) return result;

	float len = glm::length(direction);
	if (len < 0.0001f) return result;
	glm::vec3 dir = direction / len;

	JPH::RShapeCast shapeCast(
		shape,
		JPH::Vec3::sReplicate(1.0f),
		JPH::RMat44::sRotationTranslation(math::ToJoltQuat(rotation), math::ToJoltRVec3(start)),
		math::ToJoltVec3(dir * maxDistance)
	);

	JPH::ShapeCastSettings settings;
	settings.mBackFaceModeTriangles = hitInside ? JPH::EBackFaceMode::CollideWithBackFaces : JPH::EBackFaceMode::IgnoreBackFaces;
	settings.mBackFaceModeConvex = hitInside ? JPH::EBackFaceMode::CollideWithBackFaces : JPH::EBackFaceMode::IgnoreBackFaces;
	settings.mUseShrunkenShapeAndConvexRadius = false;
	settings.mReturnDeepestPoint = false;

	ClosestValidShapeCollector collector(hitInside);
	IgnoredEntitiesBodyFilter bodyFilter(ignoredEntities);
	m_PhysicsSystem->GetNarrowPhaseQuery().CastShape(shapeCast, settings, JPH::RVec3::sZero(), collector, {}, {}, bodyFilter);

	if (!collector.HadHit())
		return result;

	const JPH::ShapeCastResult& bestHit = collector.GetHit();
	const JPH::BodyLockRead lock(m_PhysicsSystem->GetBodyLockInterface(), bestHit.mBodyID2);
	if (lock.Succeeded())
	{
		result = BuildShapeCastResult(lock.GetBody(), bestHit, maxDistance);
	}

	return result;
}

std::vector<ShapeCastResult> PhysicsWorld::CastShapeAll(const JPH::Shape* shape,
	const glm::vec3& start,
	const glm::quat& rotation,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	std::vector<ShapeCastResult> results;
	if (!m_PhysicsSystem || !shape || maxDistance <= 0.0f) return results;

	float len = glm::length(direction);
	if (len < 0.0001f) return results;
	glm::vec3 dir = direction / len;

	JPH::RShapeCast shapeCast(
		shape,
		JPH::Vec3::sReplicate(1.0f),
		JPH::RMat44::sRotationTranslation(math::ToJoltQuat(rotation), math::ToJoltRVec3(start)),
		math::ToJoltVec3(dir * maxDistance)
	);

	JPH::ShapeCastSettings settings;
	settings.mBackFaceModeTriangles = hitInside ? JPH::EBackFaceMode::CollideWithBackFaces : JPH::EBackFaceMode::IgnoreBackFaces;
	settings.mBackFaceModeConvex = hitInside ? JPH::EBackFaceMode::CollideWithBackFaces : JPH::EBackFaceMode::IgnoreBackFaces;
	settings.mUseShrunkenShapeAndConvexRadius = false;
	settings.mReturnDeepestPoint = false;

	JPH::AllHitCollisionCollector<JPH::CastShapeCollector> collector;
	IgnoredEntitiesBodyFilter bodyFilter(ignoredEntities);
	m_PhysicsSystem->GetNarrowPhaseQuery().CastShape(shapeCast, settings, JPH::RVec3::sZero(), collector, {}, {}, bodyFilter);

	if (!collector.HadHit())
		return results;

	auto& hits = collector.mHits;
	std::sort(hits.begin(), hits.end(), [](const JPH::ShapeCastResult& a, const JPH::ShapeCastResult& b) {
		return a.mFraction < b.mFraction;
	});

	results.reserve(hits.size());
	for (const auto& hit : hits)
	{
		if (!hitInside && hit.mFraction <= 0.0001f) continue;

		const JPH::BodyLockRead lock(m_PhysicsSystem->GetBodyLockInterface(), hit.mBodyID2);
		if (!lock.Succeeded()) continue;

		results.push_back(BuildShapeCastResult(lock.GetBody(), hit, maxDistance));
	}

	return results;
}

ShapeCastResult PhysicsWorld::SphereCast(const glm::vec3& start,
	float radius,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	JPH::SphereShape shape(std::max(0.001f, radius));
	return CastShape(&shape, start, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), direction, maxDistance, hitInside, ignoredEntities);
}

std::vector<ShapeCastResult> PhysicsWorld::SphereCastAll(const glm::vec3& start,
	float radius,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	JPH::SphereShape shape(std::max(0.001f, radius));
	return CastShapeAll(&shape, start, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), direction, maxDistance, hitInside, ignoredEntities);
}

ShapeCastResult PhysicsWorld::BoxCast(const glm::vec3& start,
	const glm::vec3& halfExtent,
	const glm::quat& rotation,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	glm::vec3 ext = glm::max(halfExtent, glm::vec3(0.001f));
	JPH::BoxShape shape(math::ToJoltVec3(ext));
	return CastShape(&shape, start, rotation, direction, maxDistance, hitInside, ignoredEntities);
}

std::vector<ShapeCastResult> PhysicsWorld::BoxCastAll(const glm::vec3& start,
	const glm::vec3& halfExtent,
	const glm::quat& rotation,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	glm::vec3 ext = glm::max(halfExtent, glm::vec3(0.001f));
	JPH::BoxShape shape(math::ToJoltVec3(ext));
	return CastShapeAll(&shape, start, rotation, direction, maxDistance, hitInside, ignoredEntities);
}

ShapeCastResult PhysicsWorld::CapsuleCast(const glm::vec3& start,
	float radius,
	float halfHeight,
	const glm::quat& rotation,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	JPH::CapsuleShape shape(std::max(0.001f, halfHeight), std::max(0.001f, radius));
	return CastShape(&shape, start, rotation, direction, maxDistance, hitInside, ignoredEntities);
}

std::vector<ShapeCastResult> PhysicsWorld::CapsuleCastAll(const glm::vec3& start,
	float radius,
	float halfHeight,
	const glm::quat& rotation,
	const glm::vec3& direction,
	float maxDistance,
	bool hitInside,
	const std::vector<entt::entity>& ignoredEntities)
{
	JPH::CapsuleShape shape(std::max(0.001f, halfHeight), std::max(0.001f, radius));
	return CastShapeAll(&shape, start, rotation, direction, maxDistance, hitInside, ignoredEntities);
}

// Dynamic Constraints API

static glm::vec3 ComputePerpendicular(const glm::vec3& v)
{
	glm::vec3 normalized = glm::dot(v, v) > 0.0001f ? glm::normalize(v) : glm::vec3(0.0f, 1.0f, 0.0f);
	if (std::abs(normalized.y) < 0.99f)
		return glm::normalize(glm::cross(normalized, glm::vec3(0.0f, 1.0f, 0.0f)));
	return glm::normalize(glm::cross(normalized, glm::vec3(1.0f, 0.0f, 0.0f)));
}

uint64_t PhysicsWorld::CreateDynamicConstraint(RigidbodyComponent* a, RigidbodyComponent* b, const JPH::TwoBodyConstraintSettings& settings)
{
	if (!m_PhysicsSystem || !a || a->RuntimeBodyID.IsInvalid()) return 0;

	JPH::Ref<JPH::TwoBodyConstraint> constraint;
	if (b && !b->RuntimeBodyID.IsInvalid())
	{
		if (a->RuntimeBodyID == b->RuntimeBodyID) return 0;
		JPH::BodyID bodyIDs[2] = { a->RuntimeBodyID, b->RuntimeBodyID };
		JPH::BodyLockMultiWrite lock(m_PhysicsSystem->GetBodyLockInterface(), bodyIDs, 2);
		JPH::Body* bA = lock.GetBody(0);
		JPH::Body* bB = lock.GetBody(1);
		if (!bA || !bB) return 0;
		constraint = settings.Create(*bA, *bB);
	}
	else
	{
		JPH::BodyLockWrite lock(m_PhysicsSystem->GetBodyLockInterface(), a->RuntimeBodyID);
		if (!lock.Succeeded()) return 0;
		constraint = settings.Create(lock.GetBody(), JPH::Body::sFixedToWorld);
	}

	if (!constraint) return 0;

	uint64_t id = m_NextConstraintId++;
	m_PhysicsSystem->AddConstraint(constraint.GetPtr());
	m_DynamicConstraints[id] = constraint;
	return id;
}

uint64_t PhysicsWorld::CreateFixedConstraint(RigidbodyComponent* a, RigidbodyComponent* b, bool autoDetect)
{
	JPH::FixedConstraintSettings settings;
	settings.mSpace = JPH::EConstraintSpace::WorldSpace;
	settings.mAutoDetectPoint = autoDetect;
	return CreateDynamicConstraint(a, b, settings);
}

uint64_t PhysicsWorld::CreatePointConstraint(RigidbodyComponent* a, RigidbodyComponent* b, const glm::vec3& pivot, bool worldSpace)
{
	JPH::PointConstraintSettings settings;
	settings.mSpace = worldSpace ? JPH::EConstraintSpace::WorldSpace : JPH::EConstraintSpace::LocalToBodyCOM;
	settings.mPoint1 = math::ToJoltRVec3(pivot);
	settings.mPoint2 = math::ToJoltRVec3(pivot);
	return CreateDynamicConstraint(a, b, settings);
}

uint64_t PhysicsWorld::CreateDistanceConstraint(RigidbodyComponent* a, RigidbodyComponent* b,
	const glm::vec3& pointA, const glm::vec3& pointB, float minDistance, float maxDistance, bool worldSpace)
{
	JPH::DistanceConstraintSettings settings;
	settings.mSpace = worldSpace ? JPH::EConstraintSpace::WorldSpace : JPH::EConstraintSpace::LocalToBodyCOM;
	settings.mPoint1 = math::ToJoltRVec3(pointA);
	settings.mPoint2 = math::ToJoltRVec3(pointB);
	settings.mMinDistance = minDistance;
	settings.mMaxDistance = maxDistance;
	return CreateDynamicConstraint(a, b, settings);
}

uint64_t PhysicsWorld::CreateHingeConstraint(RigidbodyComponent* a, RigidbodyComponent* b,
	const glm::vec3& pivot, const glm::vec3& axis, float minAngle, float maxAngle, bool worldSpace)
{
	glm::vec3 norm = ComputePerpendicular(axis);

	JPH::HingeConstraintSettings settings;
	settings.mSpace = worldSpace ? JPH::EConstraintSpace::WorldSpace : JPH::EConstraintSpace::LocalToBodyCOM;
	settings.mPoint1 = math::ToJoltRVec3(pivot);
	settings.mPoint2 = math::ToJoltRVec3(pivot);
	settings.mHingeAxis1 = math::ToJoltVec3(axis);
	settings.mHingeAxis2 = math::ToJoltVec3(axis);
	settings.mNormalAxis1 = math::ToJoltVec3(norm);
	settings.mNormalAxis2 = math::ToJoltVec3(norm);
	settings.mLimitsMin = minAngle;
	settings.mLimitsMax = maxAngle;
	return CreateDynamicConstraint(a, b, settings);
}

uint64_t PhysicsWorld::CreateSliderConstraint(RigidbodyComponent* a, RigidbodyComponent* b,
	const glm::vec3& sliderAxis, float minLimit, float maxLimit, bool worldSpace)
{
	glm::vec3 norm = ComputePerpendicular(sliderAxis);

	JPH::SliderConstraintSettings settings;
	settings.mSpace = worldSpace ? JPH::EConstraintSpace::WorldSpace : JPH::EConstraintSpace::LocalToBodyCOM;
	settings.mAutoDetectPoint = true;
	settings.mSliderAxis1 = math::ToJoltVec3(sliderAxis);
	settings.mSliderAxis2 = math::ToJoltVec3(sliderAxis);
	settings.mNormalAxis1 = math::ToJoltVec3(norm);
	settings.mNormalAxis2 = math::ToJoltVec3(norm);
	settings.mLimitsMin = minLimit;
	settings.mLimitsMax = maxLimit;
	return CreateDynamicConstraint(a, b, settings);
}

uint64_t PhysicsWorld::CreateConeConstraint(RigidbodyComponent* a, RigidbodyComponent* b,
	const glm::vec3& pivot, const glm::vec3& axis, float halfAngle, bool worldSpace)
{
	JPH::ConeConstraintSettings settings;
	settings.mSpace = worldSpace ? JPH::EConstraintSpace::WorldSpace : JPH::EConstraintSpace::LocalToBodyCOM;
	settings.mPoint1 = math::ToJoltRVec3(pivot);
	settings.mPoint2 = math::ToJoltRVec3(pivot);
	settings.mTwistAxis1 = math::ToJoltVec3(axis);
	settings.mTwistAxis2 = math::ToJoltVec3(axis);
	settings.mHalfConeAngle = halfAngle;
	return CreateDynamicConstraint(a, b, settings);
}

bool PhysicsWorld::DestroyConstraint(uint64_t constraintId)
{
	if (!m_PhysicsSystem) return false;
	auto it = m_DynamicConstraints.find(constraintId);
	if (it == m_DynamicConstraints.end()) return false;

	m_PhysicsSystem->RemoveConstraint(it->second.GetPtr());
	m_DynamicConstraints.erase(it);
	return true;
}

bool PhysicsWorld::SetConstraintEnabled(uint64_t constraintId, bool enabled)
{
	auto it = m_DynamicConstraints.find(constraintId);
	if (it == m_DynamicConstraints.end() || !it->second) return false;

	it->second->SetEnabled(enabled);
	return true;
}

bool PhysicsWorld::IsConstraintEnabled(uint64_t constraintId)
{
	auto it = m_DynamicConstraints.find(constraintId);
	if (it == m_DynamicConstraints.end() || !it->second) return false;

	return it->second->GetEnabled();
}

void PhysicsWorld::SetHingeLimits(uint64_t constraintId, float minAngle, float maxAngle)
{
	if (auto* hinge = GetConstraintAs<JPH::HingeConstraint>(constraintId))
		hinge->SetLimits(minAngle, maxAngle);
}

void PhysicsWorld::SetHingeMotor(uint64_t constraintId, bool enabled, float targetVelocity, float maxTorque)
{
	if (auto* hinge = GetConstraintAs<JPH::HingeConstraint>(constraintId))
	{
		float absTorque = std::abs(maxTorque);
		hinge->GetMotorSettings().mMinTorqueLimit = -absTorque;
		hinge->GetMotorSettings().mMaxTorqueLimit = absTorque;
		hinge->SetTargetAngularVelocity(targetVelocity);
		hinge->SetMotorState(enabled ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
	}
}

float PhysicsWorld::GetHingeAngle(uint64_t constraintId)
{
	if (auto* hinge = GetConstraintAs<JPH::HingeConstraint>(constraintId))
		return hinge->GetCurrentAngle();
	return 0.0f;
}

void PhysicsWorld::SetSliderLimits(uint64_t constraintId, float minLimit, float maxLimit)
{
	if (auto* slider = GetConstraintAs<JPH::SliderConstraint>(constraintId))
		slider->SetLimits(minLimit, maxLimit);
}

void PhysicsWorld::SetSliderMotor(uint64_t constraintId, bool enabled, float targetVelocity, float maxForce)
{
	if (auto* slider = GetConstraintAs<JPH::SliderConstraint>(constraintId))
	{
		float absForce = std::abs(maxForce);
		slider->GetMotorSettings().mMinForceLimit = -absForce;
		slider->GetMotorSettings().mMaxForceLimit = absForce;
		slider->SetTargetVelocity(targetVelocity);
		slider->SetMotorState(enabled ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
	}
}

float PhysicsWorld::GetSliderPosition(uint64_t constraintId)
{
	if (auto* slider = GetConstraintAs<JPH::SliderConstraint>(constraintId))
		return slider->GetCurrentPosition();
	return 0.0f;
}

void PhysicsWorld::SetDistanceRange(uint64_t constraintId, float minDistance, float maxDistance)
{
	if (auto* dist = GetConstraintAs<JPH::DistanceConstraint>(constraintId))
		dist->SetDistance(minDistance, maxDistance);
}

void PhysicsWorld::DestroyAllDynamicConstraints()
{
	if (m_PhysicsSystem)
	{
		for (auto& [id, c] : m_DynamicConstraints)
		{
			if (c)
				m_PhysicsSystem->RemoveConstraint(c.GetPtr());
		}
	}
	m_DynamicConstraints.clear();
}
