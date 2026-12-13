#pragma once
#include "Jolt/Jolt.h"
#include <Jolt/Physics/PhysicsSystem.h>
#include "Renderer/JoltDebugRenderer.h"

namespace rv {
class Scene;
class Camera;
}

namespace rv::Physics {

class PhysicsDebugDrawer
{
public:
	void Draw(Scene& scene, JPH::PhysicsSystem& physicsSystem, Camera& camera);

private:
	JoltDebugRenderer m_JoltDebugRenderer;
	JPH::BodyIDVector m_BodyIDs;
};

}
