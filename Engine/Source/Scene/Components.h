#pragma once

#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "Scene/Components/MaterialComponent.h"
#include "Scene/Components/PointLightComponent.h"
#include "Scene/Components/DirectionalLightComponent.h"
#include "Scene/Components/SpotLightComponent.h"
#include "Scene/Components/PrefabComponent.h"
#include "Scene/Components/ScriptComponent.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/AudioEmitterComponent.h"
#include "Scene/Components/ParticleEmitterComponent.h"
#include "Scene/Components/AnimatorComponent.h"
#include "Scene/Components/SkeletalMeshComponent.h"
#include "Scene/Components/SkeletalMeshRendererComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/BlendShapeComponent.h"
#include "Scene/Components/SpringBoneComponent.h"
#include "Scene/Components/IKComponent.h"
#include "Scene/Components/BoneAttachmentComponent.h"
#include "Scene/Components/UIComponents.h"
#include "Scene/Components/DecalComponent.h"
#include "Scene/Components/ReflectionProbeComponent.h"
#include "Scene/Components/PhysicsConstraintComponent.h"
#include "Scene/Components/NavMeshSurfaceComponent.h"
#include "Scene/Components/NavMeshAgentComponent.h"
#include "Scene/Components/NavMeshObstacleComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"

namespace rv {

enum class ComponentType
{
	Transform,
	Tag, 
	MeshRenderer,
	Mesh, 
	SceneTree, 
	UUID, 
	Material, 
	PointLight,
	DirectionalLight,
	SpotLight,
	Prefab,
	Script,
	Camera,
	Rigidbody,
	CharacterBody,
	BoxCollider,
	SphereCollider,
	CapsuleCollider,
	CylinderCollider,
	MeshCollider,
	ConvexHullCollider,
	AudioEmitterComponent,
	ParticleEmitterComponent,
	AnimatorComponent,
	SkeletalMeshComponent,
	SkeletalMeshMeshRenderer,
	SkeletonComponent,
	BlendShapeComponent,
	UICanvas,
	RectTransform,
	UIImage,
	UIText,
	UIButton,
	UISlider,
	UIProgressBar,
	Decal,
	ReflectionProbe,
	PhysicsConstraint,
	NavMeshSurface,
	NavMeshAgent,
	NavMeshObstacle,
	Terrain,
	TerrainCollider,
};

}
