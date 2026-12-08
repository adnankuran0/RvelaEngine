#include "rvelapch.h"
#include "ConstraintBuilder.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/PhysicsConstraintComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "Math/JoltMath.h"

#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/ConeConstraint.h>

#include <cmath>

using namespace rv::Physics;

bool ConstraintBuilder::BuildConstraintComponent(
	JPH::PhysicsSystem& physicsSystem,
	entt::registry& reg,
	entt::entity e,
	PhysicsConstraintComponent& comp)
{
	auto* rbA = reg.try_get<RigidbodyComponent>(e);
	if (!rbA || rbA->RuntimeBodyID.IsInvalid()) return false;

	JPH::BodyID bodyA_ID = rbA->RuntimeBodyID;
	JPH::BodyID bodyB_ID = JPH::BodyID();

	if (comp.connectedEntityUUID != 0)
	{
		entt::entity targetEntity = entt::null;
		auto uuidView = reg.view<UUIDComponent>();
		for (auto other : uuidView)
		{
			if (uuidView.get<UUIDComponent>(other).uuid == comp.connectedEntityUUID)
			{
				targetEntity = other;
				break;
			}
		}

		if (targetEntity == entt::null || !reg.valid(targetEntity))
			return false;

		auto* rbB = reg.try_get<RigidbodyComponent>(targetEntity);
		if (!rbB || rbB->RuntimeBodyID.IsInvalid())
			return false;

		bodyB_ID = rbB->RuntimeBodyID;
	}

	if (comp.runtimeConstraint)
	{
		physicsSystem.RemoveConstraint(comp.runtimeConstraint.GetPtr());
		comp.runtimeConstraint = nullptr;
	}

	JPH::Ref<JPH::TwoBodyConstraint> constraint;
	JPH::EConstraintSpace space = comp.space == ConstraintSpace::LocalSpace
		? JPH::EConstraintSpace::LocalToBodyCOM
		: JPH::EConstraintSpace::WorldSpace;

	auto createWithSettings = [&](const JPH::TwoBodyConstraintSettings& settings) {
		if (bodyB_ID.IsInvalid())
		{
			JPH::BodyLockWrite lockA(physicsSystem.GetBodyLockInterface(), bodyA_ID);
			if (lockA.Succeeded())
			{
				constraint = settings.Create(lockA.GetBody(), JPH::Body::sFixedToWorld);
			}
		}
		else
		{
			if (bodyA_ID == bodyB_ID) return;
			JPH::BodyID bodyIDs[2] = { bodyA_ID, bodyB_ID };
			JPH::BodyLockMultiWrite lock(physicsSystem.GetBodyLockInterface(), bodyIDs, 2);
			JPH::Body* bA = lock.GetBody(0);
			JPH::Body* bB = lock.GetBody(1);
			if (bA && bB)
			{
				constraint = settings.Create(*bA, *bB);
			}
		}
	};

	switch (comp.type)
	{
	case ConstraintType::Fixed:
	{
		JPH::FixedConstraintSettings settings;
		settings.mSpace = space;
		settings.mAutoDetectPoint = comp.autoDetectPoints;
		if (!comp.autoDetectPoints)
		{
			settings.mPoint1 = math::ToJoltRVec3(comp.anchorA);
			settings.mPoint2 = math::ToJoltRVec3(comp.anchorB);
		}
		createWithSettings(settings);
		break;
	}
	case ConstraintType::Point:
	{
		JPH::PointConstraintSettings settings;
		settings.mSpace = space;
		settings.mPoint1 = math::ToJoltRVec3(comp.anchorA);
		settings.mPoint2 = math::ToJoltRVec3(comp.anchorB);
		createWithSettings(settings);
		break;
	}
	case ConstraintType::Distance:
	{
		JPH::DistanceConstraintSettings settings;
		settings.mSpace = space;
		settings.mPoint1 = math::ToJoltRVec3(comp.anchorA);
		settings.mPoint2 = math::ToJoltRVec3(comp.anchorB);
		settings.mMinDistance = comp.minLimit;
		settings.mMaxDistance = comp.maxLimit;
		if (comp.springFrequency > 0.0f)
		{
			settings.mLimitsSpringSettings.mMode = JPH::ESpringMode::FrequencyAndDamping;
			settings.mLimitsSpringSettings.mFrequency = comp.springFrequency;
			settings.mLimitsSpringSettings.mDamping = comp.springDamping;
		}
		createWithSettings(settings);
		break;
	}
	case ConstraintType::Hinge:
	{
		JPH::HingeConstraintSettings settings;
		settings.mSpace = space;
		settings.mPoint1 = math::ToJoltRVec3(comp.anchorA);
		settings.mPoint2 = math::ToJoltRVec3(comp.anchorB);
		settings.mHingeAxis1 = math::ToJoltVec3(comp.axisA);
		settings.mHingeAxis2 = math::ToJoltVec3(comp.axisB);
		settings.mNormalAxis1 = math::ToJoltVec3(comp.normalA);
		settings.mNormalAxis2 = math::ToJoltVec3(comp.normalB);
		settings.mLimitsMin = comp.minLimit;
		settings.mLimitsMax = comp.maxLimit;
		settings.mMaxFrictionTorque = comp.maxFriction;
		if (comp.motorEnabled)
		{
			float absTorque = std::abs(comp.motorMaxForce);
			settings.mMotorSettings.mMinTorqueLimit = -absTorque;
			settings.mMotorSettings.mMaxTorqueLimit = absTorque;
		}
		createWithSettings(settings);
		if (constraint && comp.motorEnabled)
		{
			auto* hinge = static_cast<JPH::HingeConstraint*>(constraint.GetPtr());
			hinge->SetTargetAngularVelocity(comp.motorTargetVelocity);
			hinge->SetMotorState(JPH::EMotorState::Velocity);
		}
		break;
	}
	case ConstraintType::Slider:
	{
		JPH::SliderConstraintSettings settings;
		settings.mSpace = space;
		settings.mAutoDetectPoint = comp.autoDetectPoints;
		settings.mPoint1 = math::ToJoltRVec3(comp.anchorA);
		settings.mPoint2 = math::ToJoltRVec3(comp.anchorB);
		settings.mSliderAxis1 = math::ToJoltVec3(comp.axisA);
		settings.mSliderAxis2 = math::ToJoltVec3(comp.axisB);
		settings.mNormalAxis1 = math::ToJoltVec3(comp.normalA);
		settings.mNormalAxis2 = math::ToJoltVec3(comp.normalB);
		settings.mLimitsMin = comp.minLimit;
		settings.mLimitsMax = comp.maxLimit;
		settings.mMaxFrictionForce = comp.maxFriction;
		if (comp.motorEnabled)
		{
			float absForce = std::abs(comp.motorMaxForce);
			settings.mMotorSettings.mMinForceLimit = -absForce;
			settings.mMotorSettings.mMaxForceLimit = absForce;
		}
		createWithSettings(settings);
		if (constraint && comp.motorEnabled)
		{
			auto* slider = static_cast<JPH::SliderConstraint*>(constraint.GetPtr());
			slider->SetTargetVelocity(comp.motorTargetVelocity);
			slider->SetMotorState(JPH::EMotorState::Velocity);
		}
		break;
	}
	case ConstraintType::Cone:
	{
		JPH::ConeConstraintSettings settings;
		settings.mSpace = space;
		settings.mPoint1 = math::ToJoltRVec3(comp.anchorA);
		settings.mPoint2 = math::ToJoltRVec3(comp.anchorB);
		settings.mTwistAxis1 = math::ToJoltVec3(comp.axisA);
		settings.mTwistAxis2 = math::ToJoltVec3(comp.axisB);
		settings.mHalfConeAngle = comp.maxLimit;
		createWithSettings(settings);
		break;
	}
	}

	if (!constraint) return false;

	constraint->SetEnabled(comp.enabled);
	physicsSystem.AddConstraint(constraint.GetPtr());
	comp.runtimeConstraint = constraint;
	comp.ClearDirty();
	return true;
}

void ConstraintBuilder::RemoveConstraintComponent(
	JPH::PhysicsSystem& physicsSystem,
	PhysicsConstraintComponent& comp)
{
	if (comp.runtimeConstraint)
	{
		physicsSystem.RemoveConstraint(comp.runtimeConstraint.GetPtr());
		comp.runtimeConstraint = nullptr;
	}
}
