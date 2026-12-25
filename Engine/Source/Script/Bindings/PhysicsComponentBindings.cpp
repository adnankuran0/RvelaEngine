#include "rvelapch.h"
#include "sol/sol.hpp"
#include "PhysicsBindings.h"
#include "Physics/PhysicsWorld.h"
#include "Physics/PhysicsSystem.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/PhysicsConstraintComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "Physics/UserData.h"
#include "Scene/Entity.h"
#include "Core/Engine.h"
#include "Script/ComponentHandle.h"
#include "Math/RvelaMath.h"
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>

using RigidbodyHandle = rv::ComponentHandle<rv::RigidbodyComponent>;
using CharacterBodyHandle = rv::ComponentHandle<rv::CharacterBodyComponent>;
using CapsuleColliderHandle = rv::ComponentHandle<rv::CapsuleColliderComponent>;
using BoxColliderHandle = rv::ComponentHandle<rv::BoxColliderComponent>;
using SphereColliderHandle = rv::ComponentHandle<rv::SphereColliderComponent>;
using PhysicsConstraintHandle = rv::ComponentHandle<rv::PhysicsConstraintComponent>;

using namespace rv;
using namespace rv::Physics;

void rv::LuaBindings::RegisterPhysicsComponentBindings(sol::state& lua)
{
	auto GetPW = []() -> PhysicsWorld& {
		return Engine::Get()->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld();
	};

	lua.new_usertype<RigidbodyHandle>("RigidbodyComponent",
		"IsValid", &RigidbodyHandle::IsValid,
		"mass", sol::property(
			[](RigidbodyHandle& h) { return h.Get() ? h.Get()->mass : 0.0f; },
			[](RigidbodyHandle& h, float mass) { if (auto* c = h.Get()) c->mass = mass; }
		),
		"motionType", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetMotionType(h.Get()) : MotionType::STATIC; },
			[=](RigidbodyHandle& h, MotionType type) { if (auto* c = h.Get()) GetPW().SetMotionType(c, type); }
		),
		"velocity", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetLinearVelocity(h.Get()) : glm::vec3(0.0f); },
			[=](RigidbodyHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) GetPW().SetLinearVelocity(c, v); }
		),
		"maxVelocity", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetMaxLinearVelocity(h.Get()) : 0.0f; },
			[=](RigidbodyHandle& h, float max) { if (auto* c = h.Get()) GetPW().SetMaxLinearVelocity(c, max); }
		),
		"angularVelocity", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetAngularVelocity(h.Get()) : glm::vec3(0.0f); },
			[=](RigidbodyHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) GetPW().SetAngularVelocity(c, v); }
		),
		"maxAngularVelocity", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetMaxAngularVelocity(h.Get()) : 0.0f; },
			[=](RigidbodyHandle& h, float max) { if (auto* c = h.Get()) GetPW().SetMaxAngularVelocity(c, max); }
		),
		"friction", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetFriction(h.Get()) : 0.0f; },
			[=](RigidbodyHandle& h, float f) { if (auto* c = h.Get()) GetPW().SetFriction(c, f); }
		),
		"gravityFactor", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetGravityFactor(h.Get()) : 0.0f; },
			[=](RigidbodyHandle& h, float g) { if (auto* c = h.Get()) GetPW().SetGravityFactor(c, g); }
		),
		"restitution", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetRestitution(h.Get()) : 0.0f; },
			[=](RigidbodyHandle& h, float r) { if (auto* c = h.Get()) GetPW().SetRestitution(c, r); }
		),
		"isSensor", sol::property(
			[=](RigidbodyHandle& h) { return h.Get() ? GetPW().IsSensor(h.Get()) : false; },
			[=](RigidbodyHandle& h, bool sensor) { if (auto* c = h.Get()) GetPW().SetIsSensor(c, sensor); }
		),
		"centerOfMass", sol::property([=](RigidbodyHandle& h) { return h.Get() ? GetPW().GetCenterOfMassPosition(h.Get()) : glm::vec3(0.0f); }),

		"position", sol::property(
			[](RigidbodyHandle& h) { return h.Get() && h.entity.HasComponent<TransformComponent>() ? h.entity.GetComponent<TransformComponent>().GetPosition() : glm::vec3(0.0f); },
			[=](RigidbodyHandle& h, const glm::vec3& p) { if (auto* c = h.Get()) GetPW().SetPosition(c, p); }
		),
		"rotation", sol::property(
			[](RigidbodyHandle& h) { return h.Get() && h.entity.HasComponent<TransformComponent>() ? h.entity.GetComponent<TransformComponent>().GetRotation() : glm::quat(); },
			[=](RigidbodyHandle& h, const glm::quat& r) { if (auto* c = h.Get()) GetPW().SetRotation(c, r); }
		),
		"eulerRotation", sol::property(
			[](RigidbodyHandle& h) { return h.Get() && h.entity.HasComponent<TransformComponent>() ? h.entity.GetComponent<TransformComponent>().GetEulerRotation() : glm::vec3(0.0f); },
			[=](RigidbodyHandle& h, const glm::vec3& euler) { if (auto* c = h.Get()) GetPW().SetRotation(c, math::EulerToQuat(euler)); }
		),

		"collisionLayer", sol::property(
			[](RigidbodyHandle& h) { return h.Get() ? h.Get()->collisionFilter.layer : 0u; },
			[=](RigidbodyHandle& h, uint32_t l) {
				if (auto* c = h.Get()) {
					c->collisionFilter.layer = l;
					if (!c->RuntimeBodyID.IsInvalid()) {
						if (auto* ud = reinterpret_cast<rv::Physics::UserData*>(GetPW().BodyInterface().GetUserData(c->RuntimeBodyID)))
							ud->filter.layer = l;
					}
				}
			}
		),
		"collisionMask", sol::property(
			[](RigidbodyHandle& h) { return h.Get() ? h.Get()->collisionFilter.mask : 0u; },
			[=](RigidbodyHandle& h, uint32_t m) {
				if (auto* c = h.Get()) {
					c->collisionFilter.mask = m;
					if (!c->RuntimeBodyID.IsInvalid()) {
						if (auto* ud = reinterpret_cast<rv::Physics::UserData*>(GetPW().BodyInterface().GetUserData(c->RuntimeBodyID)))
							ud->filter.mask = m;
					}
				}
			}
		),

		"MoveKinematic", [=](RigidbodyHandle& h, const glm::vec3& p, const glm::quat& r, float dt) { if (auto* c = h.Get()) GetPW().MoveKinematic(c, p, r, dt); },
		"AddForce", [=](RigidbodyHandle& h, const glm::vec3& f) { if (auto* c = h.Get()) GetPW().AddForce(c, f); },
		"AddImpulse", [=](RigidbodyHandle& h, const glm::vec3& i) { if (auto* c = h.Get()) GetPW().AddImpulse(c, i); },
		"AddTorque", [=](RigidbodyHandle& h, const glm::vec3& t) { if (auto* c = h.Get()) GetPW().AddTorque(c, t); },
		"AddAngularImpulse", [=](RigidbodyHandle& h, const glm::vec3& i) { if (auto* c = h.Get()) GetPW().AddAngularImpulse(c, i); },
		"AddLinearVelocity", [=](RigidbodyHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) GetPW().AddLinearVelocity(c, v); }
	);

	lua.new_usertype<CharacterBodyHandle>("CharacterBodyComponent",
		"IsValid", &CharacterBodyHandle::IsValid,
		"position", sol::property(
			[=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterPosition(h.Get()) : glm::vec3(0.0f); },
			[=](CharacterBodyHandle& h, const glm::vec3& p) { if (auto* c = h.Get()) GetPW().SetCharacterPosition(c, p); }
		),
		"rotation", sol::property(
			[=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterRotation(h.Get()) : glm::quat(); },
			[=](CharacterBodyHandle& h, const glm::quat& r) { if (auto* c = h.Get()) GetPW().SetCharacterRotation(c, r); }
		),
		"velocity", sol::property(
			[=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterLinearVelocity(h.Get()) : glm::vec3(0.0f); },
			[=](CharacterBodyHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) GetPW().SetCharacterLinearVelocity(c, v); }
		),
		"up", sol::property(
			[=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterUp(h.Get()) : glm::vec3(0.0f); },
			[=](CharacterBodyHandle& h, const glm::vec3& up) { if (auto* c = h.Get()) GetPW().SetCharacterUp(c, up); }
		),
		"maxSlopeAngle", sol::property(
			[=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterMaxSlopeAngle(h.Get()) : 0.0f; },
			[=](CharacterBodyHandle& h, float angle) { if (auto* c = h.Get()) GetPW().SetCharacterMaxSlopeAngle(c, angle); }
		),
		"stopOnSlopes", sol::property(
			[](CharacterBodyHandle& h) { return h.Get() ? h.Get()->stopOnSlopes : false; },
			[](CharacterBodyHandle& h, bool v) { if (auto* c = h.Get()) c->stopOnSlopes = v; }
		),
		"isGrounded", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().IsCharacterGrounded(h.Get()) : false; }),
		"isOnSteepGround", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().IsCharacterOnSteepGround(h.Get()) : false; }),
		"isInAir", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().IsCharacterInAir(h.Get()) : false; }),
		"isNotSupported", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().IsCharacterNotSupported(h.Get()) : false; }),
		"centerOfMass", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterCenterOfMassPosition(h.Get()) : glm::vec3(0.0f); }),
		"groundNormal", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterGroundNormal(h.Get()) : glm::vec3(0.0f); }),
		"groundVelocity", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterGroundVelocity(h.Get()) : glm::vec3(0.0f); }),
		"groundPosition", sol::property([=](CharacterBodyHandle& h) { return h.Get() ? GetPW().GetCharacterGroundPosition(h.Get()) : glm::vec3(0.0f); }),
		"collisionLayer", sol::property(
			[](CharacterBodyHandle& h) { return h.Get() ? h.Get()->collisionFilter.layer : 0u; },
			[](CharacterBodyHandle& h, uint32_t l) {
				if (auto* c = h.Get()) {
					c->collisionFilter.layer = l;
					if (c->character) {
						if (auto* ud = reinterpret_cast<rv::Physics::UserData*>(c->character->GetUserData()))
							ud->filter.layer = l;
					}
				}
			}
		),
		"collisionMask", sol::property(
			[](CharacterBodyHandle& h) { return h.Get() ? h.Get()->collisionFilter.mask : 0u; },
			[](CharacterBodyHandle& h, uint32_t m) {
				if (auto* c = h.Get()) {
					c->collisionFilter.mask = m;
					if (c->character) {
						if (auto* ud = reinterpret_cast<rv::Physics::UserData*>(c->character->GetUserData()))
							ud->filter.mask = m;
					}
				}
			}
		)
	);

	lua.new_usertype<CapsuleColliderHandle>("CapsuleColliderComponent",
		"IsValid", &CapsuleColliderHandle::IsValid,
		"radius", sol::property(
			[](CapsuleColliderHandle& h) { return h.Get() ? h.Get()->GetRadius() : 0.0f; },
			[](CapsuleColliderHandle& h, float r) { if (auto* c = h.Get()) c->SetRadius(r); }
		),
		"halfHeight", sol::property(
			[](CapsuleColliderHandle& h) { return h.Get() ? h.Get()->GetHalfHeight() : 0.0f; },
			[](CapsuleColliderHandle& h, float hh) { if (auto* c = h.Get()) c->SetHalfHeight(hh); }
		),
		"offset", sol::property(
			[](CapsuleColliderHandle& h) { return h.Get() ? h.Get()->GetOffset() : glm::vec3(0.0f); },
			[](CapsuleColliderHandle& h, const glm::vec3& o) { if (auto* c = h.Get()) c->SetOffset(o); }
		)
	);

	lua.new_usertype<BoxColliderHandle>("BoxColliderComponent",
		"IsValid", &BoxColliderHandle::IsValid,
		"size", sol::property(
			[](BoxColliderHandle& h) { return h.Get() ? h.Get()->GetSize() : glm::vec3(0.0f); },
			[](BoxColliderHandle& h, const glm::vec3& s) { if (auto* c = h.Get()) c->SetSize(s); }
		),
		"offset", sol::property(
			[](BoxColliderHandle& h) { return h.Get() ? h.Get()->GetOffset() : glm::vec3(0.0f); },
			[](BoxColliderHandle& h, const glm::vec3& o) { if (auto* c = h.Get()) c->SetOffset(o); }
		)
	);

	lua.new_usertype<SphereColliderHandle>("SphereColliderComponent",
		"IsValid", &SphereColliderHandle::IsValid,
		"radius", sol::property(
			[](SphereColliderHandle& h) { return h.Get() ? h.Get()->GetRadius() : 0.0f; },
			[](SphereColliderHandle& h, float r) { if (auto* c = h.Get()) c->SetRadius(r); }
		),
		"offset", sol::property(
			[](SphereColliderHandle& h) { return h.Get() ? h.Get()->GetOffset() : glm::vec3(0.0f); },
			[](SphereColliderHandle& h, const glm::vec3& o) { if (auto* c = h.Get()) c->SetOffset(o); }
		)
	);

	lua.new_usertype<PhysicsConstraintHandle>("PhysicsConstraintComponent",
		"IsValid", &PhysicsConstraintHandle::IsValid,
		"type", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->type : ConstraintType::Fixed; },
			[](PhysicsConstraintHandle& h, ConstraintType t) { if (auto* c = h.Get()) { c->type = t; c->SetDirty(); } }
		),
		"space", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->space : ConstraintSpace::WorldSpace; },
			[](PhysicsConstraintHandle& h, ConstraintSpace s) { if (auto* c = h.Get()) { c->space = s; c->SetDirty(); } }
		),
		"enabled", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->enabled : false; },
			[](PhysicsConstraintHandle& h, bool e) {
				if (auto* c = h.Get()) {
					c->enabled = e;
					if (c->runtimeConstraint) c->runtimeConstraint->SetEnabled(e);
				}
			}
		),
		"autoDetectPoints", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->autoDetectPoints : false; },
			[](PhysicsConstraintHandle& h, bool a) { if (auto* c = h.Get()) { c->autoDetectPoints = a; c->SetDirty(); } }
		),
		"anchorA", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->anchorA : glm::vec3(0.0f); },
			[](PhysicsConstraintHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) { c->anchorA = v; c->SetDirty(); } }
		),
		"anchorB", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->anchorB : glm::vec3(0.0f); },
			[](PhysicsConstraintHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) { c->anchorB = v; c->SetDirty(); } }
		),
		"axisA", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->axisA : glm::vec3(0.0f, 1.0f, 0.0f); },
			[](PhysicsConstraintHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) { c->axisA = v; c->SetDirty(); } }
		),
		"axisB", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->axisB : glm::vec3(0.0f, 1.0f, 0.0f); },
			[](PhysicsConstraintHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) { c->axisB = v; c->SetDirty(); } }
		),
		"minLimit", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->minLimit : 0.0f; },
			[](PhysicsConstraintHandle& h, float v) { if (auto* c = h.Get()) { c->minLimit = v; c->SetDirty(); } }
		),
		"maxLimit", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->maxLimit : 0.0f; },
			[](PhysicsConstraintHandle& h, float v) { if (auto* c = h.Get()) { c->maxLimit = v; c->SetDirty(); } }
		),
		"springFrequency", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->springFrequency : 0.0f; },
			[](PhysicsConstraintHandle& h, float v) { if (auto* c = h.Get()) { c->springFrequency = v; c->SetDirty(); } }
		),
		"springDamping", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->springDamping : 0.0f; },
			[](PhysicsConstraintHandle& h, float v) { if (auto* c = h.Get()) { c->springDamping = v; c->SetDirty(); } }
		),
		"maxFriction", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->maxFriction : 0.0f; },
			[](PhysicsConstraintHandle& h, float v) { if (auto* c = h.Get()) { c->maxFriction = v; c->SetDirty(); } }
		),
		"motorEnabled", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->motorEnabled : false; },
			[](PhysicsConstraintHandle& h, bool v) { if (auto* c = h.Get()) { c->motorEnabled = v; c->SetDirty(); } }
		),
		"motorTargetVelocity", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->motorTargetVelocity : 0.0f; },
			[](PhysicsConstraintHandle& h, float v) { if (auto* c = h.Get()) { c->motorTargetVelocity = v; c->SetDirty(); } }
		),
		"motorMaxForce", sol::property(
			[](PhysicsConstraintHandle& h) { return h.Get() ? h.Get()->motorMaxForce : 0.0f; },
			[](PhysicsConstraintHandle& h, float v) { if (auto* c = h.Get()) { c->motorMaxForce = v; c->SetDirty(); } }
		),
		"SetConnectedEntity", [](PhysicsConstraintHandle& h, sol::optional<Entity> target) {
			if (auto* c = h.Get()) {
				if (target.has_value() && target.value().IsValid() && target.value().HasComponent<UUIDComponent>())
					c->connectedEntityUUID = target.value().GetComponent<UUIDComponent>().uuid;
				else
					c->connectedEntityUUID = 0;
				c->SetDirty();
			}
		},
		"GetConnectedEntity", [](PhysicsConstraintHandle& h) -> sol::optional<Entity> {
			if (auto* c = h.Get()) {
				if (c->connectedEntityUUID != 0 && h.entity.GetScene()) {
					auto& reg = h.entity.GetScene()->GetRegistry();
					auto view = reg.view<UUIDComponent>();
					for (auto e : view) {
						if (view.get<UUIDComponent>(e).uuid == c->connectedEntityUUID)
							return Entity(e, h.entity.GetScene());
					}
				}
			}
			return sol::nullopt;
		},
		"GetHingeAngle", [](PhysicsConstraintHandle& h) -> float {
			if (auto* c = h.Get(); c && c->runtimeConstraint) {
				if (auto* hinge = dynamic_cast<JPH::HingeConstraint*>(c->runtimeConstraint.GetPtr()))
					return hinge->GetCurrentAngle();
			}
			return 0.0f;
		},
		"GetSliderPosition", [](PhysicsConstraintHandle& h) -> float {
			if (auto* c = h.Get(); c && c->runtimeConstraint) {
				if (auto* slider = dynamic_cast<JPH::SliderConstraint*>(c->runtimeConstraint.GetPtr()))
					return slider->GetCurrentPosition();
			}
			return 0.0f;
		}
	);
}
