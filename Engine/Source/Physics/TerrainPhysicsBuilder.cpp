#include "rvelapch.h"
#include "TerrainPhysicsBuilder.h"
#include "ShapeBuilder.h"
#include "UserData.h"
#include "Layers.h"

#include "Scene/Scene.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Scene/Components/ColliderComponents.h"

#include "Asset/AssetManager.h"
#include "Asset/Types/PrefabAsset.h"
#include "Asset/Types/MeshAsset.h"
#include "Asset/Types/TerrainAsset.h"
#include "Math/RvelaMath.h"
#include "Math/JoltMath.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <vector>

using namespace rv;
using namespace rv::Physics;

namespace {

struct ProtoColliderPart
{
	JPH::ShapeRefC baseShape;
	glm::vec3 localOffset{ 0.0f };
	glm::quat localRot{ 1.0f, 0.0f, 0.0f, 0.0f };
	glm::vec3 localScale{ 1.0f };
};

void AppendPartShape(
	std::vector<ProtoColliderPart>& out,
	const JPH::ShapeRefC& shape,
	const glm::vec3& entityPos,
	const glm::quat& entityRot,
	const glm::vec3& entityScale,
	const glm::vec3& compOffset)
{
	if (!shape)
		return;

	ProtoColliderPart part;
	part.baseShape = shape;
	part.localOffset = entityPos + (entityRot * (entityScale * compOffset));
	part.localRot = entityRot;
	part.localScale = entityScale;
	out.push_back(std::move(part));
}

void AppendPartShapeResult(
	std::vector<ProtoColliderPart>& out,
	const JPH::ShapeSettings::ShapeResult& shapeRes,
	const glm::vec3& entityPos,
	const glm::quat& entityRot,
	const glm::vec3& entityScale,
	const glm::vec3& compOffset)
{
	if (shapeRes.IsValid())
		AppendPartShape(out, shapeRes.Get(), entityPos, entityRot, entityScale, compOffset);
}

std::vector<ProtoColliderPart> BuildPrototypeColliderParts(
	ShapeBuilder& shapeBuilder,
	const TerrainTreePrototype& proto,
	std::unordered_map<AssetUUID, Ref<PrefabAsset>>& prefabs)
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

	auto [entry, inserted] = prefabs.try_emplace(proto.prefabUUID);
	if (inserted)
		entry->second = AssetManager::Get().GetAsset<PrefabAsset>(proto.prefabUUID);

	const Ref<PrefabAsset>& prefab = entry->second;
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
		rv::math::DecomposeToQuat(worldLocal[i], entScale, entRot, entPos);

		if (ej.contains("BoxColliderComponent") && ej["BoxColliderComponent"].is_object())
		{
			BoxColliderComponent comp;
			comp.Deserialize(ej["BoxColliderComponent"]);
			glm::vec3 halfExt = glm::max(glm::abs(comp.GetSize()), glm::vec3(0.001f));
			JPH::BoxShapeSettings s(math::ToJoltVec3(halfExt));
			AppendPartShapeResult(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
		}

		if (ej.contains("SphereColliderComponent") && ej["SphereColliderComponent"].is_object())
		{
			SphereColliderComponent comp;
			comp.Deserialize(ej["SphereColliderComponent"]);
			JPH::SphereShapeSettings s(std::max(comp.GetRadius(), 0.01f));
			AppendPartShapeResult(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
		}

		if (ej.contains("CapsuleColliderComponent") && ej["CapsuleColliderComponent"].is_object())
		{
			CapsuleColliderComponent comp;
			comp.Deserialize(ej["CapsuleColliderComponent"]);
			JPH::CapsuleShapeSettings s(std::max(comp.GetHalfHeight(), 0.01f), std::max(comp.GetRadius(), 0.01f));
			AppendPartShapeResult(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
		}

		if (ej.contains("CylinderColliderComponent") && ej["CylinderColliderComponent"].is_object())
		{
			CylinderColliderComponent comp;
			comp.Deserialize(ej["CylinderColliderComponent"]);
			JPH::CylinderShapeSettings s(std::max(comp.GetHalfHeight(), 0.01f), std::max(comp.GetRadius(), 0.01f));
			AppendPartShapeResult(parts, s.Create(), entPos, entRot, entScale, comp.GetOffset());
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
				if (ej.contains("ConvexHullColliderComponent") && ej["ConvexHullColliderComponent"].is_object())
				{
					ConvexHullColliderComponent comp;
					comp.Deserialize(ej["ConvexHullColliderComponent"]);
					JPH::ShapeRefC shape = shapeBuilder.CreateConvexHullShape(*mesh, comp.GetMaxConvexRadius());
					AppendPartShape(parts, shape, entPos, entRot, entScale, comp.GetOffset());
				}

				if (ej.contains("MeshColliderComponent") && ej["MeshColliderComponent"].is_object())
				{
					MeshColliderComponent comp;
					comp.Deserialize(ej["MeshColliderComponent"]);
					JPH::ShapeRefC shape = shapeBuilder.CreateMeshShape(
						*mesh,
						comp.GetActiveEdgeTresholdAngle(),
						comp.GetMaxTrianglesPerLeaf()
					);
					AppendPartShape(parts, shape, entPos, entRot, entScale, comp.GetOffset());
				}
			}
		}
	}

	return parts;
}

} // namespace

void TerrainPhysicsBuilder::DestroyTerrainColliderBodies(
	JPH::PhysicsSystem& physicsSystem,
	UserDataPool& userDataPool,
	TerrainColliderComponent& tc)
{
	JPH::BodyInterface& bi = physicsSystem.GetBodyInterface();

	if (!tc.runtimeBodyID.IsInvalid())
	{
		UserData* data = reinterpret_cast<UserData*>(bi.GetUserData(tc.runtimeBodyID));
		userDataPool.Free(data);
		bi.RemoveBody(tc.runtimeBodyID);
		bi.DestroyBody(tc.runtimeBodyID);
		tc.runtimeBodyID = JPH::BodyID();
	}

	for (JPH::BodyID treeBody : tc.runtimeTreeBodyIDs)
	{
		if (!treeBody.IsInvalid())
		{
			UserData* data = reinterpret_cast<UserData*>(bi.GetUserData(treeBody));
			userDataPool.Free(data);
			bi.RemoveBody(treeBody);
			bi.DestroyBody(treeBody);
		}
	}
	tc.runtimeTreeBodyIDs.clear();
	tc.builtTreePrefabs.clear();
	tc.builtAssetUUID = AssetUUID::Invalid();
}

void TerrainPhysicsBuilder::RebuildTerrainTreeBodies(
	JPH::PhysicsSystem& physicsSystem,
	ShapeBuilder& shapeBuilder,
	UserDataPool& userDataPool,
	entt::entity e,
	TerrainColliderComponent& tc,
	const TransformComponent& transform,
	const TerrainAsset& asset)
{
	JPH::BodyInterface& bi = physicsSystem.GetBodyInterface();
	const bool hadExistingBodies = !tc.runtimeTreeBodyIDs.empty();

	for (JPH::BodyID treeBody : tc.runtimeTreeBodyIDs)
	{
		if (!treeBody.IsInvalid())
		{
			UserData* data = reinterpret_cast<UserData*>(bi.GetUserData(treeBody));
			userDataPool.Free(data);
			bi.RemoveBody(treeBody);
			bi.DestroyBody(treeBody);
		}
	}
	tc.runtimeTreeBodyIDs.clear();

	if (!tc.includeTreeColliders)
	{
		tc.builtTreePrefabs.clear();
		if (hadExistingBodies)
			physicsSystem.OptimizeBroadPhase();
		return;
	}

	const auto& protos = asset.GetTreePrototypes();
	const auto& instances = asset.GetTreeInstances();
	if (protos.empty() || instances.empty())
	{
		tc.builtTreePrefabs.clear();
		if (hadExistingBodies)
			physicsSystem.OptimizeBroadPhase();
		return;
	}

	std::vector<std::vector<ProtoColliderPart>> protoParts(protos.size());
	std::unordered_map<AssetUUID, Ref<PrefabAsset>> prefabs;
	bool anyColliderProto = false;
	for (size_t p = 0; p < protos.size(); ++p)
	{
		protoParts[p] = BuildPrototypeColliderParts(shapeBuilder, protos[p], prefabs);
		if (!protoParts[p].empty())
			anyColliderProto = true;
	}
	tc.builtTreePrefabs = std::move(prefabs);

	if (!anyColliderProto)
	{
		if (hadExistingBodies)
			physicsSystem.OptimizeBroadPhase();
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
			!std::isfinite(inst.Scale(protos[inst.prototypeIndex])) || !std::isfinite(inst.Yaw(protos[inst.prototypeIndex])) || !std::isfinite(inst.verticalOffset))
		{
			continue;
		}
		if (inst.Scale(protos[inst.prototypeIndex]) <= 0.001f)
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
		localTreeRot = localTreeRot * glm::angleAxis(inst.Yaw(protos[inst.prototypeIndex]), glm::vec3(0.0f, 1.0f, 0.0f));

		uint32_t cx = std::min(static_cast<uint32_t>(u * static_cast<float>(CHUNKS_PER_SIDE)), CHUNKS_PER_SIDE - 1);
		uint32_t cz = std::min(static_cast<uint32_t>(v * static_cast<float>(CHUNKS_PER_SIDE)), CHUNKS_PER_SIDE - 1);
		auto& bucket = buckets[static_cast<size_t>(cz) * CHUNKS_PER_SIDE + cx];

		for (const auto& part : parts)
		{
			glm::vec3 totalScale = glm::clamp(glm::abs(part.localScale * inst.Scale(protos[inst.prototypeIndex]) * worldScale), glm::vec3(0.01f), glm::vec3(500.0f));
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

			glm::vec3 localPartPos = glm::vec3(localXZ.x, localY, localXZ.y) + (localTreeRot * (part.localOffset * inst.Scale(protos[inst.prototypeIndex])));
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
			Layers::NON_MOVING
		);
		bcs.mFriction = tc.friction;
		bcs.mRestitution = tc.restitution;

		UserData* data = userDataPool.Allocate(tc.collisionFilter, e);
		bcs.mUserData = reinterpret_cast<JPH::uint64>(data);

		JPH::BodyID chunkBodyID = bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
		if (!chunkBodyID.IsInvalid())
			tc.runtimeTreeBodyIDs.push_back(chunkBodyID);
		else
			userDataPool.Free(data);
	}

	if (hadExistingBodies || !tc.runtimeTreeBodyIDs.empty())
		physicsSystem.OptimizeBroadPhase();
}

void TerrainPhysicsBuilder::BuildTerrainBodies(
	Scene& scene,
	JPH::PhysicsSystem& physicsSystem,
	JPH::TempAllocator& tempAllocator,
	ShapeBuilder& shapeBuilder,
	UserDataPool& userDataPool)
{
	auto& reg = scene.GetRegistry();
	auto view = reg.view<TerrainColliderComponent>();
	JPH::BodyInterface& bi = physicsSystem.GetBodyInterface();

	for (auto e : view)
	{
		auto& tc = view.get<TerrainColliderComponent>(e);

		if (!scene.IsEntityActive(e) || !reg.all_of<TransformComponent, TerrainComponent>(e))
		{
			DestroyTerrainColliderBodies(physicsSystem, userDataPool, tc);
			continue;
		}

		auto& transform = reg.get<TransformComponent>(e);
		auto& terrain = reg.get<TerrainComponent>(e);
		Ref<TerrainAsset> asset = terrain.GetTerrainAsset();
		if (!asset || !asset->IsValid())
		{
			DestroyTerrainColliderBodies(physicsSystem, userDataPool, tc);
			continue;
		}

		const glm::vec3 worldPos = transform.GetWorldPosition();
		const glm::quat worldRot = transform.GetWorldRotation();
		const glm::vec3 worldScale = transform.GetWorldScale();

		const uint32_t N = asset->GetHeightResolution();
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

		auto updateBuiltMetadata = [&]() {
			tc.builtAssetUUID = asset->GetUUID();
			tc.builtHeightResolution = N;
			tc.builtWorldWidth = asset->GetWorldWidth();
			tc.builtWorldLength = asset->GetWorldLength();
			tc.builtMaxHeight = asset->GetMaxHeight();
			tc.cachedWorldScale = worldScale;
			tc.ClearDirty();
		};

		if (structuralRebuild)
		{
			DestroyTerrainColliderBodies(physicsSystem, userDataPool, tc);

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
				LOG_ERROR("TerrainPhysicsBuilder::BuildTerrainBodies: Failed to create HeightFieldShape: {}", shapeResult.GetError().c_str());
				updateBuiltMetadata();
				continue;
			}

			JPH::BodyCreationSettings bcs(
				shapeResult.Get(),
				math::ToJoltRVec3(worldPos),
				math::ToJoltQuat(worldRot),
				JPH::EMotionType::Static,
				Layers::NON_MOVING
			);
			bcs.mFriction = tc.friction;
			bcs.mRestitution = tc.restitution;

			UserData* data = userDataPool.Allocate(tc.collisionFilter, e);
			bcs.mUserData = reinterpret_cast<JPH::uint64>(data);

			tc.runtimeBodyID = bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
			if (tc.runtimeBodyID.IsInvalid())
			{
				userDataPool.Free(data);
				updateBuiltMetadata();
				continue;
			}

			RebuildTerrainTreeBodies(physicsSystem, shapeBuilder, userDataPool, e, tc, transform, *asset);

			updateBuiltMetadata();
			tc.builtHeightRevision = asset->GetHeightRevision();
			tc.builtHoleRevision = asset->GetHoleRevision();
			tc.builtTreeRevision = asset->GetTreeRevision();
			tc.cachedWorldPos = worldPos;
			tc.cachedWorldRot = worldRot;
			asset->ClearPhysicsHeightDirtyRect();
			continue;
		}

		if (tc.runtimeBodyID.IsInvalid())
			continue;

		if (poseChanged)
		{
			bi.SetPositionAndRotation(
				tc.runtimeBodyID,
				math::ToJoltRVec3(worldPos),
				math::ToJoltQuat(worldRot),
				JPH::EActivation::DontActivate
			);
			tc.cachedWorldPos = worldPos;
			tc.cachedWorldRot = worldRot;
		}

		bool heightsOrHolesChanged = (tc.builtHeightRevision != asset->GetHeightRevision()) ||
			(tc.builtHoleRevision != asset->GetHoleRevision());
		if (heightsOrHolesChanged)
		{
			JPH::ShapeRefC currentShape = bi.GetShape(tc.runtimeBodyID);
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

					cloned->SetHeights(bx, bz, bw, bh, subSamples.data(), static_cast<intptr_t>(bw), tempAllocator);
					bi.SetShape(tc.runtimeBodyID, cloned.GetPtr(), false, JPH::EActivation::Activate);
				}
			}

			tc.builtHeightRevision = asset->GetHeightRevision();
			tc.builtHoleRevision = asset->GetHoleRevision();
			asset->ClearPhysicsHeightDirtyRect();
		}

		const bool treePlacementChanged = heightsOrHolesChanged && tc.includeTreeColliders && !asset->GetTreeInstances().empty();
		const bool prefabChanged = std::any_of(tc.builtTreePrefabs.begin(), tc.builtTreePrefabs.end(), [](const auto& entry) {
			return AssetManager::Get().GetAssetIfLoaded<PrefabAsset>(entry.first) != entry.second;
		});
		if (poseChanged || treePlacementChanged || tc.builtTreeRevision != asset->GetTreeRevision() || prefabChanged)
		{
			RebuildTerrainTreeBodies(physicsSystem, shapeBuilder, userDataPool, e, tc, transform, *asset);
			tc.builtTreeRevision = asset->GetTreeRevision();
		}
	}
}
