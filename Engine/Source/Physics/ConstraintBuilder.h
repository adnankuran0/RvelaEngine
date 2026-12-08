#pragma once
#include "Jolt/Jolt.h"
#include "Jolt/Physics/PhysicsSystem.h"
#include "entt/entt.h"

namespace rv {
struct PhysicsConstraintComponent;
}

namespace rv::Physics {

class ConstraintBuilder
{
public:
	static bool BuildConstraintComponent(
		JPH::PhysicsSystem& physicsSystem,
		entt::registry& reg,
		entt::entity e,
		PhysicsConstraintComponent& comp);

	static void RemoveConstraintComponent(
		JPH::PhysicsSystem& physicsSystem,
		PhysicsConstraintComponent& comp);
};

}
