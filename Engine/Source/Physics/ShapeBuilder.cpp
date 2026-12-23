#include "rvelapch.h"
#include "ShapeBuilder.h"
#include <Scene/Components/TransformComponent.h>
#include <Scene/Components/MeshComponent.h>
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include <Asset/Types/MeshAsset.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Core/Ref.h>
#include "Math/JoltMath.h"
#include <algorithm>
#include <cstring>

using namespace rv::Physics;

namespace {

uint32_t FloatToBits(float v)
{
	uint32_t bits = 0;
	std::memcpy(&bits, &v, sizeof(bits));
	return bits;
}

} // namespace

void ShapeBuilder::ClearCache()
{
	m_ShapeCache.clear();
}

JPH::ShapeRefC ShapeBuilder::BuildShape(entt::registry& registry, entt::entity e)
{
	JPH::StaticCompoundShapeSettings compound;

	auto& rootTransform = registry.get<TransformComponent>(e);
	const glm::vec3 rootWorldPos = rootTransform.GetWorldPosition();
	const glm::quat rootWorldRot = rootTransform.GetWorldRotation();
	const glm::quat invRootRot = glm::inverse(rootWorldRot);

	size_t colliderCount = 0;
	TraverseHierarchy(registry, e, e, rootWorldPos, invRootRot, compound, colliderCount);

	if (colliderCount == 0)
	{
		LOG_WARN("Entity with rigidbody has no colliders.");
		JPH::EmptyShapeSettings settings;
		return settings.Create().Get();
	}

	return compound.Create().Get();
}

void ShapeBuilder::TraverseHierarchy(
	entt::registry& registry,
	entt::entity root,
	entt::entity curr,
	const glm::vec3& rootWorldPos,
	const glm::quat& invRootRot,
	JPH::StaticCompoundShapeSettings& compound,
	size_t& colliderCount)
{
	if (curr == entt::null || !registry.valid(curr))
		return;

	if (curr != root)
	{
		if (auto* tree = registry.try_get<SceneTreeComponent>(curr))
		{
			if (!tree->isEffectiveActive)
				return;
		}
	}

	auto& currTransform = registry.get<TransformComponent>(curr);
	const glm::vec3 currWorldPos = currTransform.GetWorldPosition();
	const glm::quat currWorldRot = currTransform.GetWorldRotation();
	const glm::vec3 currWorldScale = currTransform.GetWorldScale();

	ShapeBuildParams params;
	params.registry = &registry;
	params.entity = curr;
	params.meshComponent = registry.try_get<MeshComponent>(curr);
	params.compoundSettings = &compound;
	params.relPos = invRootRot * (currWorldPos - rootWorldPos);
	params.relRot = invRootRot * currWorldRot;
	params.relScale = currWorldScale;

	colliderCount += TryAddBoxShape(params);
	colliderCount += TryAddSphereShape(params);
	colliderCount += TryAddCapsuleShape(params);
	colliderCount += TryAddCylinderShape(params);
	colliderCount += TryAddMeshShape(params);
	colliderCount += TryAddConvexHullShape(params);

	if (auto* tree = registry.try_get<SceneTreeComponent>(curr))
	{
		for (entt::entity child : tree->children)
		{
			if (child == entt::null || !registry.valid(child))
				continue;

			if (registry.any_of<RigidbodyComponent, CharacterBodyComponent>(child))
				continue;

			TraverseHierarchy(registry, root, child, rootWorldPos, invRootRot, compound, colliderCount);
		}
	}
}

void ShapeBuilder::AddPartToCompound(ShapeBuildParams& params, JPH::ShapeRefC shape, const glm::vec3& offset)
{
	glm::vec3 posInBody = params.relPos + params.relRot * (params.relScale * offset);
	params.compoundSettings->AddShape(
		math::ToJoltVec3(posInBody),
		math::ToJoltQuat(params.relRot),
		shape,
		static_cast<JPH::uint32>(params.entity)
	);
}

bool ShapeBuilder::TryAddBoxShape(ShapeBuildParams& params)
{
	if (auto* box = params.registry->try_get<BoxColliderComponent>(params.entity))
	{
		glm::vec3 scaledSize = glm::max(glm::abs(box->GetSize() * params.relScale), glm::vec3(0.001f));
		JPH::BoxShapeSettings boxSettings(math::ToJoltVec3(scaledSize));
		auto res = boxSettings.Create();
		if (!res.IsValid())
			return false;

		AddPartToCompound(params, res.Get(), box->GetOffset());
		return true;
	}
	return false;
}

bool ShapeBuilder::TryAddSphereShape(ShapeBuildParams& params)
{
	if (auto* sphere = params.registry->try_get<SphereColliderComponent>(params.entity))
	{
		JPH::SphereShapeSettings sphereSettings(std::max(sphere->GetRadius(), 0.001f));
		auto res = sphereSettings.Create();
		if (!res.IsValid())
			return false;

		JPH::ShapeRefC shape = TryApplyScale(res.Get(), params.relScale);
		AddPartToCompound(params, shape, sphere->GetOffset());
		return true;
	}
	return false;
}

bool ShapeBuilder::TryAddCapsuleShape(ShapeBuildParams& params)
{
	if (auto* capsule = params.registry->try_get<CapsuleColliderComponent>(params.entity))
	{
		JPH::CapsuleShapeSettings capsuleSettings(
			std::max(capsule->GetHalfHeight(), 0.001f),
			std::max(capsule->GetRadius(), 0.001f)
		);
		auto res = capsuleSettings.Create();
		if (!res.IsValid())
			return false;

		JPH::ShapeRefC shape = TryApplyScale(res.Get(), params.relScale);
		AddPartToCompound(params, shape, capsule->GetOffset());
		return true;
	}
	return false;
}

bool ShapeBuilder::TryAddCylinderShape(ShapeBuildParams& params)
{
	if (auto* cylinder = params.registry->try_get<CylinderColliderComponent>(params.entity))
	{
		JPH::CylinderShapeSettings cylinderSettings(
			std::max(cylinder->GetHalfHeight(), 0.001f),
			std::max(cylinder->GetRadius(), 0.001f)
		);
		auto res = cylinderSettings.Create();
		if (!res.IsValid())
			return false;

		JPH::ShapeRefC shape = TryApplyScale(res.Get(), params.relScale);
		AddPartToCompound(params, shape, cylinder->GetOffset());
		return true;
	}
	return false;
}

JPH::ShapeRefC ShapeBuilder::CreateMeshShape(const MeshAsset& mesh, float activeEdgeThreshold, int maxTrianglesPerLeaf, const glm::mat3* vertexTransform)
{
	const int clampedLeaf = std::max(1, maxTrianglesPerLeaf);
	const AssetUUID uuid = vertexTransform ? AssetUUID::Invalid() : mesh.GetUUID();
	if (uuid.IsValid())
	{
		ShapeCacheKey key{ uuid, FloatToBits(activeEdgeThreshold), clampedLeaf, false };
		if (auto it = m_ShapeCache.find(key); it != m_ShapeCache.end())
			return it->second;
	}

	const auto& verts = mesh.GetVertices();
	const auto& indices = mesh.GetIndices();
	if (indices.size() < 3 || verts.empty())
		return nullptr;

	JPH::Array<JPH::Float3> joltVertices;
	joltVertices.reserve(verts.size());
	for (const auto& v : verts)
	{
		const auto pos = vertexTransform ? *vertexTransform * v.position : v.position;
		joltVertices.push_back(JPH::Float3(pos.x, pos.y, pos.z));
	}

	JPH::Array<JPH::IndexedTriangle> joltTriangles;
	joltTriangles.reserve(indices.size() / 3);
	const bool flip = vertexTransform && glm::determinant(*vertexTransform) < 0.0f;
	for (size_t i = 0; i + 2 < indices.size(); i += 3)
		joltTriangles.push_back(JPH::IndexedTriangle(indices[i], indices[i + (flip ? 2 : 1)], indices[i + (flip ? 1 : 2)]));

	JPH::MeshShapeSettings meshSettings;
	meshSettings.mTriangleVertices = std::move(joltVertices);
	meshSettings.mIndexedTriangles = std::move(joltTriangles);
	meshSettings.mActiveEdgeCosThresholdAngle = activeEdgeThreshold;
	meshSettings.mMaxTrianglesPerLeaf = clampedLeaf;

	auto res = meshSettings.Create();
	if (!res.IsValid())
		return nullptr;

	JPH::ShapeRefC shape = res.Get();
	if (uuid.IsValid())
	{
		ShapeCacheKey key{ uuid, FloatToBits(activeEdgeThreshold), clampedLeaf, false };
		m_ShapeCache.emplace(key, shape);
	}
	return shape;
}

JPH::ShapeRefC ShapeBuilder::CreateConvexHullShape(const MeshAsset& mesh, float maxConvexRadius, const glm::mat3* vertexTransform)
{
	const float clampedRadius = std::max(0.0f, maxConvexRadius);
	const AssetUUID uuid = vertexTransform ? AssetUUID::Invalid() : mesh.GetUUID();
	if (uuid.IsValid())
	{
		ShapeCacheKey key{ uuid, FloatToBits(clampedRadius), 0, true };
		if (auto it = m_ShapeCache.find(key); it != m_ShapeCache.end())
			return it->second;
	}

	const auto& verts = mesh.GetVertices();
	if (verts.size() < 3)
		return nullptr;

	JPH::Array<JPH::Vec3> points;
	points.reserve(verts.size());
	for (const auto& v : verts)
		points.push_back(math::ToJoltVec3(vertexTransform ? *vertexTransform * v.position : v.position));

	JPH::ConvexHullShapeSettings convexHullSettings(points);
	convexHullSettings.mMaxConvexRadius = clampedRadius;
	auto res = convexHullSettings.Create();
	if (!res.IsValid())
		return nullptr;

	JPH::ShapeRefC shape = res.Get();
	if (uuid.IsValid())
	{
		ShapeCacheKey key{ uuid, FloatToBits(clampedRadius), 0, true };
		m_ShapeCache.emplace(key, shape);
	}
	return shape;
}

bool ShapeBuilder::TryAddMeshShape(ShapeBuildParams& params)
{
	if (auto* meshCollider = params.registry->try_get<MeshColliderComponent>(params.entity))
	{
		if (!params.meshComponent) return false;
		Ref<MeshAsset> mesh = params.meshComponent->GetMesh();
		if (!mesh || !mesh->IsValid()) return false;

		JPH::ShapeRefC shape = CreateMeshShape(
			*mesh,
			meshCollider->GetActiveEdgeTresholdAngle(),
			meshCollider->GetMaxTrianglesPerLeaf()
		);
		if (!shape) return false;

		shape = TryApplyScale(shape, params.relScale);
		AddPartToCompound(params, shape, meshCollider->GetOffset());
		return true;
	}
	return false;
}

bool ShapeBuilder::TryAddConvexHullShape(ShapeBuildParams& params)
{
	if (auto* convexHullCollider = params.registry->try_get<ConvexHullColliderComponent>(params.entity))
	{
		if (!params.meshComponent) return false;
		Ref<MeshAsset> mesh = params.meshComponent->GetMesh();
		if (!mesh || !mesh->IsValid()) return false;

		JPH::ShapeRefC shape = CreateConvexHullShape(*mesh, convexHullCollider->GetMaxConvexRadius());
		if (!shape) return false;

		shape = TryApplyScale(shape, params.relScale);
		AddPartToCompound(params, shape, convexHullCollider->GetOffset());
		return true;
	}
	return false;
}

JPH::ShapeRefC ShapeBuilder::TryApplyScale(JPH::ShapeRefC shape, const glm::vec3& scale)
{
	if (!shape)
		return shape;

	static constexpr glm::vec3 identity(1.0f);
	if (glm::all(glm::epsilonEqual(scale, identity, 0.0001f)))
		return shape;

	glm::vec3 safeScale = glm::max(glm::abs(scale), glm::vec3(0.001f));
	if (scale.x < 0.0f) safeScale.x = -safeScale.x;
	if (scale.y < 0.0f) safeScale.y = -safeScale.y;
	if (scale.z < 0.0f) safeScale.z = -safeScale.z;

	JPH::Shape::ShapeResult shapeResult = shape->ScaleShape(math::ToJoltVec3(safeScale));
	return shapeResult.IsValid() ? shapeResult.Get() : shape;
}
