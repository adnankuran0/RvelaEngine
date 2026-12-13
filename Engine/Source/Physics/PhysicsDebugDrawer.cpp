#include "rvelapch.h"
#include "PhysicsDebugDrawer.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/CompoundShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>

#include "Scene/Scene.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include "Renderer/DebugRenderer.h"
#include "Renderer/Camera.h"
#include "Math/JoltMath.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace rv::Physics {

namespace {

constexpr float kColliderFadeStart = 40.0f;
constexpr float kColliderMaxDist = 85.0f;
constexpr float kColliderFillFadeStart = 22.0f;
constexpr float kColliderFillMaxDist = 45.0f;
constexpr float kTerrainColliderFadeStart = 5.0f;
constexpr float kTerrainColliderRadius = 14.0f;
constexpr int kMaxMeshDebugTriangles = 2048;

float SmoothFade(float distance, float fadeStart, float fadeEnd)
{
	const float t = std::clamp((distance - fadeStart) / (fadeEnd - fadeStart), 0.0f, 1.0f);
	return 1.0f - t * t * (3.0f - 2.0f * t);
}

float DistanceToAABB(const glm::vec3& point, const AABB& box)
{
	const glm::vec3 closest = glm::clamp(point, box.min, box.max);
	return glm::length(point - closest);
}

glm::vec3 TransformPoint(const glm::mat4& model, const glm::vec3& localPoint)
{
	return glm::vec3(model * glm::vec4(localPoint, 1.0f));
}

void DrawDebugCircle(DebugRenderer& renderer, const glm::mat4& model, const glm::vec3& center,
	const glm::vec3& axisA, const glm::vec3& axisB, float radius, int segments, const glm::vec4& color)
{
	constexpr float twoPi = 6.28318530718f;
	glm::vec3 prev = TransformPoint(model, center + axisA * radius);
	for (int i = 1; i <= segments; ++i)
	{
		const float angle = (static_cast<float>(i) / static_cast<float>(segments)) * twoPi;
		const glm::vec3 next = TransformPoint(model, center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius);
		renderer.DrawLine(prev, next, color);
		prev = next;
	}
}

void DrawDebugSemiCircle(DebugRenderer& renderer, const glm::mat4& model, const glm::vec3& center,
	const glm::vec3& axisA, const glm::vec3& axisB, float radius, int segments, const glm::vec4& color)
{
	constexpr float pi = 3.14159265359f;
	glm::vec3 prev = TransformPoint(model, center + axisA * radius);
	for (int i = 1; i <= segments; ++i)
	{
		const float angle = (static_cast<float>(i) / static_cast<float>(segments)) * pi;
		const glm::vec3 next = TransformPoint(model, center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius);
		renderer.DrawLine(prev, next, color);
		prev = next;
	}
}

void DrawDebugBoxShape(DebugRenderer& renderer, const glm::mat4& model, const glm::vec3& halfExtent,
	const glm::vec4& lineColor, const glm::vec4& fillColor)
{
	const glm::vec3 hx(halfExtent.x, 0.0f, 0.0f);
	const glm::vec3 hy(0.0f, halfExtent.y, 0.0f);
	const glm::vec3 hz(0.0f, 0.0f, halfExtent.z);

	const glm::vec3 c[8] = {
		TransformPoint(model, -hx - hy - hz),
		TransformPoint(model,  hx - hy - hz),
		TransformPoint(model,  hx - hy + hz),
		TransformPoint(model, -hx - hy + hz),
		TransformPoint(model, -hx + hy - hz),
		TransformPoint(model,  hx + hy - hz),
		TransformPoint(model,  hx + hy + hz),
		TransformPoint(model, -hx + hy + hz)
	};

	if (fillColor.a > 0.005f)
	{
		renderer.DrawSolidQuad(c[0], c[1], c[2], c[3], fillColor);
		renderer.DrawSolidQuad(c[4], c[5], c[6], c[7], fillColor);
		renderer.DrawSolidQuad(c[0], c[1], c[5], c[4], fillColor);
		renderer.DrawSolidQuad(c[2], c[3], c[7], c[6], fillColor);
		renderer.DrawSolidQuad(c[0], c[3], c[7], c[4], fillColor);
		renderer.DrawSolidQuad(c[1], c[2], c[6], c[5], fillColor);
	}

	renderer.DrawLine(c[0], c[1], lineColor);
	renderer.DrawLine(c[1], c[2], lineColor);
	renderer.DrawLine(c[2], c[3], lineColor);
	renderer.DrawLine(c[3], c[0], lineColor);

	renderer.DrawLine(c[4], c[5], lineColor);
	renderer.DrawLine(c[5], c[6], lineColor);
	renderer.DrawLine(c[6], c[7], lineColor);
	renderer.DrawLine(c[7], c[4], lineColor);

	renderer.DrawLine(c[0], c[4], lineColor);
	renderer.DrawLine(c[1], c[5], lineColor);
	renderer.DrawLine(c[2], c[6], lineColor);
	renderer.DrawLine(c[3], c[7], lineColor);
}

void DrawDebugSphereShape(DebugRenderer& renderer, const glm::mat4& model, float radius,
	const glm::vec4& lineColor, const glm::vec4& fillColor)
{
	if (fillColor.a > 0.005f)
	{
		constexpr int rings = 6;
		constexpr int slices = 12;
		constexpr float pi = 3.14159265359f;
		constexpr float twoPi = 6.28318530718f;

		for (int r = 0; r < rings; ++r)
		{
			const float phi0 = -pi * 0.5f + pi * (static_cast<float>(r) / static_cast<float>(rings));
			const float phi1 = -pi * 0.5f + pi * (static_cast<float>(r + 1) / static_cast<float>(rings));
			const float y0 = radius * std::sin(phi0);
			const float y1 = radius * std::sin(phi1);
			const float cr0 = radius * std::cos(phi0);
			const float cr1 = radius * std::cos(phi1);

			for (int s = 0; s < slices; ++s)
			{
				const float th0 = twoPi * (static_cast<float>(s) / static_cast<float>(slices));
				const float th1 = twoPi * (static_cast<float>(s + 1) / static_cast<float>(slices));
				const float c0 = std::cos(th0), s0 = std::sin(th0);
				const float c1 = std::cos(th1), s1 = std::sin(th1);

				const glm::vec3 p00 = TransformPoint(model, glm::vec3(cr0 * c0, y0, cr0 * s0));
				const glm::vec3 p10 = TransformPoint(model, glm::vec3(cr0 * c1, y0, cr0 * s1));
				const glm::vec3 p11 = TransformPoint(model, glm::vec3(cr1 * c1, y1, cr1 * s1));
				const glm::vec3 p01 = TransformPoint(model, glm::vec3(cr1 * c0, y1, cr1 * s0));

				if (r == 0)
					renderer.DrawSolidTriangle(p00, p11, p01, fillColor);
				else if (r == rings - 1)
					renderer.DrawSolidTriangle(p00, p10, p11, fillColor);
				else
					renderer.DrawSolidQuad(p00, p10, p11, p01, fillColor);
			}
		}
	}

	constexpr int segments = 24;
	const glm::vec3 origin(0.0f);
	DrawDebugCircle(renderer, model, origin, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), radius, segments, lineColor);
	DrawDebugCircle(renderer, model, origin, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), radius, segments, lineColor);
	DrawDebugCircle(renderer, model, origin, glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), radius, segments, lineColor);
}

void DrawDebugCapsuleShape(DebugRenderer& renderer, const glm::mat4& model, float halfHeight, float radius,
	const glm::vec4& lineColor, const glm::vec4& fillColor)
{
	if (fillColor.a > 0.005f)
	{
		constexpr int slices = 12;
		constexpr int capRings = 3;
		constexpr float halfPi = 1.57079632679f;
		constexpr float twoPi = 6.28318530718f;

		for (int s = 0; s < slices; ++s)
		{
			const float th0 = twoPi * (static_cast<float>(s) / static_cast<float>(slices));
			const float th1 = twoPi * (static_cast<float>(s + 1) / static_cast<float>(slices));
			const float c0 = std::cos(th0), s0 = std::sin(th0);
			const float c1 = std::cos(th1), s1 = std::sin(th1);

			const glm::vec3 b0 = TransformPoint(model, glm::vec3(radius * c0, -halfHeight, radius * s0));
			const glm::vec3 b1 = TransformPoint(model, glm::vec3(radius * c1, -halfHeight, radius * s1));
			const glm::vec3 t1 = TransformPoint(model, glm::vec3(radius * c1,  halfHeight, radius * s1));
			const glm::vec3 t0 = TransformPoint(model, glm::vec3(radius * c0,  halfHeight, radius * s0));
			renderer.DrawSolidQuad(b0, b1, t1, t0, fillColor);

			for (int r = 0; r < capRings; ++r)
			{
				const float phi0 = halfPi * (static_cast<float>(r) / static_cast<float>(capRings));
				const float phi1 = halfPi * (static_cast<float>(r + 1) / static_cast<float>(capRings));
				const float cr0 = radius * std::cos(phi0);
				const float cr1 = radius * std::cos(phi1);
				const float dy0 = radius * std::sin(phi0);
				const float dy1 = radius * std::sin(phi1);

				const glm::vec3 tp00 = TransformPoint(model, glm::vec3(cr0 * c0, halfHeight + dy0, cr0 * s0));
				const glm::vec3 tp10 = TransformPoint(model, glm::vec3(cr0 * c1, halfHeight + dy0, cr0 * s1));
				const glm::vec3 tp11 = TransformPoint(model, glm::vec3(cr1 * c1, halfHeight + dy1, cr1 * s1));
				const glm::vec3 tp01 = TransformPoint(model, glm::vec3(cr1 * c0, halfHeight + dy1, cr1 * s0));

				const glm::vec3 bp00 = TransformPoint(model, glm::vec3(cr0 * c0, -halfHeight - dy0, cr0 * s0));
				const glm::vec3 bp10 = TransformPoint(model, glm::vec3(cr0 * c1, -halfHeight - dy0, cr0 * s1));
				const glm::vec3 bp11 = TransformPoint(model, glm::vec3(cr1 * c1, -halfHeight - dy1, cr1 * s1));
				const glm::vec3 bp01 = TransformPoint(model, glm::vec3(cr1 * c0, -halfHeight - dy1, cr1 * s0));

				if (r == capRings - 1)
				{
					renderer.DrawSolidTriangle(tp00, tp10, tp11, fillColor);
					renderer.DrawSolidTriangle(bp00, bp10, bp11, fillColor);
				}
				else
				{
					renderer.DrawSolidQuad(tp00, tp10, tp11, tp01, fillColor);
					renderer.DrawSolidQuad(bp00, bp10, bp11, bp01, fillColor);
				}
			}
		}
	}

	const glm::vec3 topCenter(0.0f, halfHeight, 0.0f);
	const glm::vec3 botCenter(0.0f, -halfHeight, 0.0f);

	DrawDebugCircle(renderer, model, topCenter, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), radius, 20, lineColor);
	DrawDebugCircle(renderer, model, botCenter, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), radius, 20, lineColor);

	DrawDebugSemiCircle(renderer, model, topCenter, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), radius, 10, lineColor);
	DrawDebugSemiCircle(renderer, model, topCenter, glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), radius, 10, lineColor);
	DrawDebugSemiCircle(renderer, model, botCenter, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0), radius, 10, lineColor);
	DrawDebugSemiCircle(renderer, model, botCenter, glm::vec3(0, 0, 1), glm::vec3(0, -1, 0), radius, 10, lineColor);

	const glm::vec3 offsets[4] = {
		glm::vec3(radius, 0.0f, 0.0f),
		glm::vec3(-radius, 0.0f, 0.0f),
		glm::vec3(0.0f, 0.0f, radius),
		glm::vec3(0.0f, 0.0f, -radius)
	};
	for (const glm::vec3& off : offsets)
	{
		renderer.DrawLine(TransformPoint(model, botCenter + off), TransformPoint(model, topCenter + off), lineColor);
	}
}

void DrawDebugCylinderShape(DebugRenderer& renderer, const glm::mat4& model, float halfHeight, float radius,
	const glm::vec4& lineColor, const glm::vec4& fillColor)
{
	if (fillColor.a > 0.005f)
	{
		constexpr int slices = 12;
		constexpr float twoPi = 6.28318530718f;
		const glm::vec3 topCenterW = TransformPoint(model, glm::vec3(0.0f, halfHeight, 0.0f));
		const glm::vec3 botCenterW = TransformPoint(model, glm::vec3(0.0f, -halfHeight, 0.0f));

		for (int s = 0; s < slices; ++s)
		{
			const float th0 = twoPi * (static_cast<float>(s) / static_cast<float>(slices));
			const float th1 = twoPi * (static_cast<float>(s + 1) / static_cast<float>(slices));
			const glm::vec3 b0 = TransformPoint(model, glm::vec3(radius * std::cos(th0), -halfHeight, radius * std::sin(th0)));
			const glm::vec3 b1 = TransformPoint(model, glm::vec3(radius * std::cos(th1), -halfHeight, radius * std::sin(th1)));
			const glm::vec3 t1 = TransformPoint(model, glm::vec3(radius * std::cos(th1),  halfHeight, radius * std::sin(th1)));
			const glm::vec3 t0 = TransformPoint(model, glm::vec3(radius * std::cos(th0),  halfHeight, radius * std::sin(th0)));

			renderer.DrawSolidQuad(b0, b1, t1, t0, fillColor);
			renderer.DrawSolidTriangle(topCenterW, t0, t1, fillColor);
			renderer.DrawSolidTriangle(botCenterW, b1, b0, fillColor);
		}
	}

	const glm::vec3 topCenter(0.0f, halfHeight, 0.0f);
	const glm::vec3 botCenter(0.0f, -halfHeight, 0.0f);
	DrawDebugCircle(renderer, model, topCenter, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), radius, 20, lineColor);
	DrawDebugCircle(renderer, model, botCenter, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), radius, 20, lineColor);

	const glm::vec3 offsets[4] = {
		glm::vec3(radius, 0.0f, 0.0f),
		glm::vec3(-radius, 0.0f, 0.0f),
		glm::vec3(0.0f, 0.0f, radius),
		glm::vec3(0.0f, 0.0f, -radius)
	};
	for (const glm::vec3& off : offsets)
	{
		renderer.DrawLine(TransformPoint(model, botCenter + off), TransformPoint(model, topCenter + off), lineColor);
	}
}

void DrawDebugConvexHullShape(DebugRenderer& renderer, const JPH::ConvexHullShape* hull,
	const glm::mat4& model, const glm::vec3& scale, const glm::vec4& lineColor, const glm::vec4& fillColor)
{
	const JPH::uint numPoints = hull->GetNumPoints();
	if (numPoints == 0)
		return;

	std::vector<glm::vec3> worldPoints(numPoints);
	for (JPH::uint i = 0; i < numPoints; ++i)
	{
		const glm::vec3 localPt = math::FromJoltVec3(hull->GetPoint(i)) * scale;
		worldPoints[i] = TransformPoint(model, localPt);
	}

	std::unordered_set<uint64_t> drawnEdges;
	const JPH::uint numFaces = hull->GetNumFaces();
	drawnEdges.reserve(static_cast<size_t>(numFaces) * 3);

	JPH::uint faceVerts[64];
	for (JPH::uint f = 0; f < numFaces; ++f)
	{
		const JPH::uint vertCount = std::min(hull->GetFaceVertices(f, 64, faceVerts), 64u);
		if (vertCount < 2)
			continue;

		if (fillColor.a > 0.005f && vertCount >= 3)
		{
			const glm::vec3& v0 = worldPoints[faceVerts[0]];
			for (JPH::uint j = 1; j + 1 < vertCount; ++j)
				renderer.DrawSolidTriangle(v0, worldPoints[faceVerts[j]], worldPoints[faceVerts[j + 1]], fillColor);
		}

		for (JPH::uint j = 0; j < vertCount; ++j)
		{
			const uint32_t a = faceVerts[j];
			const uint32_t b = faceVerts[(j + 1) % vertCount];
			const uint64_t edgeKey = (static_cast<uint64_t>(std::min(a, b)) << 32) | static_cast<uint64_t>(std::max(a, b));
			if (drawnEdges.insert(edgeKey).second)
				renderer.DrawLine(worldPoints[a], worldPoints[b], lineColor);
		}
	}
}

void DrawDebugMeshShape(DebugRenderer& renderer, const JPH::MeshShape* meshShape,
	const JPH::RMat44& comTransform, const JPH::Vec3& scale, const glm::vec3& cameraPos,
	const glm::vec4& lineColor, const glm::vec4& fillColor)
{
	const JPH::Vec3 halfRange(kColliderMaxDist, kColliderMaxDist, kColliderMaxDist);
	const JPH::Vec3 camJolt = math::ToJoltVec3(cameraPos);
	const JPH::AABox queryBox(camJolt - halfRange, camJolt + halfRange);

	JPH::Shape::GetTrianglesContext ctx;
	meshShape->GetTrianglesStart(
		ctx,
		queryBox,
		JPH::Vec3(comTransform.GetTranslation()),
		comTransform.GetQuaternion(),
		scale
	);

	constexpr int batchSize = 64;
	JPH::Float3 verts[batchSize * 3];
	int drawnTriangles = 0;

	glm::vec4 meshLineColor = lineColor;
	meshLineColor.a *= 0.78f;
	glm::vec4 meshFillColor = fillColor;
	meshFillColor.a *= 0.70f;

	while (drawnTriangles < kMaxMeshDebugTriangles)
	{
		const int remaining = kMaxMeshDebugTriangles - drawnTriangles;
		const int req = std::min(batchSize, std::max(remaining, JPH::Shape::cGetTrianglesMinTrianglesRequested));
		const int count = meshShape->GetTrianglesNext(ctx, req, verts);
		if (count <= 0)
			break;

		const int toDraw = std::min(count, remaining);
		for (int i = 0; i < toDraw; ++i)
		{
			const glm::vec3 v0 = math::FromJoltFloat3(verts[i * 3 + 0]);
			const glm::vec3 v1 = math::FromJoltFloat3(verts[i * 3 + 1]);
			const glm::vec3 v2 = math::FromJoltFloat3(verts[i * 3 + 2]);

			if (meshFillColor.a > 0.005f)
				renderer.DrawSolidTriangle(v0, v1, v2, meshFillColor);
			renderer.DrawTriangle(v0, v1, v2, meshLineColor);
		}
		drawnTriangles += toDraw;
	}
}

void DrawDebugHeightFieldShape(DebugRenderer& renderer, const JPH::HeightFieldShape* heightField,
	const JPH::RMat44& comTransform, const JPH::Vec3& scale, const glm::vec3& cameraPos, const glm::vec3& baseColor)
{
	const JPH::Vec3 camJolt = math::ToJoltVec3(cameraPos);
	const JPH::Vec3 queryExtent(kTerrainColliderRadius, 24.0f, kTerrainColliderRadius);
	const JPH::AABox queryBox(camJolt - queryExtent, camJolt + queryExtent);

	JPH::Shape::GetTrianglesContext ctx;
	heightField->GetTrianglesStart(
		ctx,
		queryBox,
		JPH::Vec3(comTransform.GetTranslation()),
		comTransform.GetQuaternion(),
		scale
	);

	constexpr int batchSize = 64;
	JPH::Float3 verts[batchSize * 3];
	int drawnTriangles = 0;

	while (drawnTriangles < 1024)
	{
		const int count = heightField->GetTrianglesNext(ctx, batchSize, verts);
		if (count <= 0)
			break;

		for (int i = 0; i < count; ++i)
		{
			const glm::vec3 v0 = math::FromJoltFloat3(verts[i * 3 + 0]);
			const glm::vec3 v1 = math::FromJoltFloat3(verts[i * 3 + 1]);
			const glm::vec3 v2 = math::FromJoltFloat3(verts[i * 3 + 2]);
			const glm::vec3 center = (v0 + v1 + v2) * (1.0f / 3.0f);
			const glm::vec2 deltaXZ(center.x - cameraPos.x, center.z - cameraPos.z);
			const float distXZ = glm::length(deltaXZ);
			if (distXZ >= kTerrainColliderRadius)
				continue;

			const float fade = SmoothFade(distXZ, kTerrainColliderFadeStart, kTerrainColliderRadius);
			if (fade <= 0.01f)
				continue;

			const glm::vec4 fillColor(baseColor, 0.07f * fade);
			const glm::vec4 lineColor(baseColor, 0.42f * fade);
			renderer.DrawSolidTriangle(v0, v1, v2, fillColor);
			renderer.DrawTriangle(v0, v1, v2, lineColor);
			++drawnTriangles;
		}
	}
}

void DrawJoltShapeRecursive(DebugRenderer& renderer, Camera& camera, const glm::mat4& viewProj,
	const JPH::Shape* shape, const JPH::RMat44& comTransform, const JPH::Vec3& scale,
	const glm::vec3& baseColor, const glm::vec4& lineColor, const glm::vec4& fillColor)
{
	if (!shape)
		return;

	const glm::vec3& cameraPos = camera.Position;

	switch (shape->GetSubType())
	{
	case JPH::EShapeSubType::Empty:
		break;

	case JPH::EShapeSubType::Box:
	{
		const auto* box = static_cast<const JPH::BoxShape*>(shape);
		const glm::vec3 scaledHalfExtent = glm::abs(math::FromJoltVec3(scale)) * math::FromJoltVec3(box->GetHalfExtent());
		DrawDebugBoxShape(renderer, math::FromJoltMat44(comTransform), scaledHalfExtent, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::Sphere:
	{
		const auto* sphere = static_cast<const JPH::SphereShape*>(shape);
		const float radius = std::abs(scale.GetX()) * sphere->GetRadius();
		DrawDebugSphereShape(renderer, math::FromJoltMat44(comTransform), radius, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::Capsule:
	{
		const auto* capsule = static_cast<const JPH::CapsuleShape*>(shape);
		const float uniformScale = std::abs(scale.GetX());
		const float radius = uniformScale * capsule->GetRadius();
		const float halfHeight = uniformScale * capsule->GetHalfHeightOfCylinder();
		DrawDebugCapsuleShape(renderer, math::FromJoltMat44(comTransform), halfHeight, radius, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::Cylinder:
	{
		const auto* cyl = static_cast<const JPH::CylinderShape*>(shape);
		const float radius = std::max(std::abs(scale.GetX()), std::abs(scale.GetZ())) * cyl->GetRadius();
		const float halfHeight = std::abs(scale.GetY()) * cyl->GetHalfHeight();
		DrawDebugCylinderShape(renderer, math::FromJoltMat44(comTransform), halfHeight, radius, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::ConvexHull:
	{
		const auto* hull = static_cast<const JPH::ConvexHullShape*>(shape);
		DrawDebugConvexHullShape(renderer, hull, math::FromJoltMat44(comTransform), math::FromJoltVec3(scale), lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::Mesh:
	{
		const auto* meshShape = static_cast<const JPH::MeshShape*>(shape);
		DrawDebugMeshShape(renderer, meshShape, comTransform, scale, cameraPos, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::HeightField:
	{
		const auto* heightField = static_cast<const JPH::HeightFieldShape*>(shape);
		DrawDebugHeightFieldShape(renderer, heightField, comTransform, scale, cameraPos, baseColor);
		break;
	}

	case JPH::EShapeSubType::Scaled:
	{
		const auto* scaled = static_cast<const JPH::ScaledShape*>(shape);
		DrawJoltShapeRecursive(renderer, camera, viewProj, scaled->GetInnerShape(), comTransform, scale * scaled->GetScale(), baseColor, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::RotatedTranslated:
	{
		const auto* rt = static_cast<const JPH::RotatedTranslatedShape*>(shape);
		const JPH::RMat44 childTransform = comTransform * JPH::RMat44::sRotation(rt->GetRotation());
		DrawJoltShapeRecursive(renderer, camera, viewProj, rt->GetInnerShape(), childTransform, scale, baseColor, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::OffsetCenterOfMass:
	{
		const auto* offsetCom = static_cast<const JPH::OffsetCenterOfMassShape*>(shape);
		const JPH::RMat44 childTransform = comTransform * JPH::RMat44::sTranslation(-(scale * offsetCom->GetOffset()));
		DrawJoltShapeRecursive(renderer, camera, viewProj, offsetCom->GetInnerShape(), childTransform, scale, baseColor, lineColor, fillColor);
		break;
	}

	case JPH::EShapeSubType::StaticCompound:
	case JPH::EShapeSubType::MutableCompound:
	{
		const auto* compound = static_cast<const JPH::CompoundShape*>(shape);
		const auto& subShapes = compound->GetSubShapes();
		const bool cullPerSubShape = subShapes.size() > 1;
		for (const JPH::CompoundShape::SubShape& sub : subShapes)
		{
			const JPH::RMat44 subTransform = comTransform * sub.GetLocalTransformNoScale(scale);
			const JPH::Vec3 subScale = sub.TransformScale(scale);

			if (cullPerSubShape && sub.mShape)
			{
				const JPH::AABox subJoltBounds = sub.mShape->GetWorldSpaceBounds(subTransform, subScale);
				const AABB subBounds{ math::FromJoltVec3(subJoltBounds.mMin), math::FromJoltVec3(subJoltBounds.mMax) };
				if (!camera.Intersects(viewProj, subBounds))
					continue;

				const float subDist = DistanceToAABB(cameraPos, subBounds);
				if (subDist >= kColliderMaxDist)
					continue;

				const float subLineFade = SmoothFade(subDist, kColliderFadeStart, kColliderMaxDist);
				const float subFillFade = SmoothFade(subDist, kColliderFillFadeStart, kColliderFillMaxDist);
				if (subLineFade <= 0.01f)
					continue;

				const glm::vec4 subLineColor(baseColor, 0.85f * subLineFade);
				const glm::vec4 subFillColor(baseColor, 0.14f * subFillFade);
				DrawJoltShapeRecursive(renderer, camera, viewProj, sub.mShape, subTransform, subScale, baseColor, subLineColor, subFillColor);
				continue;
			}

			DrawJoltShapeRecursive(renderer, camera, viewProj, sub.mShape, subTransform, subScale, baseColor, lineColor, fillColor);
		}
		break;
	}

	default:
		break;
	}
}

glm::vec3 GetBodyDebugColor(const JPH::Body& body)
{
	if (body.IsSensor())
		return glm::vec3(0.24f, 0.92f, 0.56f);

	switch (body.GetMotionType())
	{
	case JPH::EMotionType::Static:
		return glm::vec3(0.22f, 0.76f, 1.0f);
	case JPH::EMotionType::Kinematic:
		return glm::vec3(0.76f, 0.44f, 1.0f);
	case JPH::EMotionType::Dynamic:
		return body.IsActive()
			? glm::vec3(1.0f, 0.68f, 0.20f)
			: glm::vec3(0.50f, 0.62f, 0.78f);
	default:
		return glm::vec3(0.22f, 0.76f, 1.0f);
	}
}

} // namespace

void PhysicsDebugDrawer::Draw(Scene& scene, JPH::PhysicsSystem& physicsSystem, Camera& camera)
{
	auto& renderer = DebugRenderer::Get();
	const glm::mat4 viewProj = camera.GetProjectionMatrix() * camera.GetViewMatrix();
	const glm::vec3 cameraPos = camera.Position;

	m_BodyIDs.clear();
	physicsSystem.GetBodies(m_BodyIDs);

	const JPH::BodyLockInterface& lockInterface = physicsSystem.GetBodyLockInterface();
	for (const JPH::BodyID& bodyID : m_BodyIDs)
	{
		JPH::BodyLockRead lock(lockInterface, bodyID);
		if (!lock.Succeeded())
			continue;

		const JPH::Body& body = lock.GetBody();
		const JPH::Shape* shape = body.GetShape();
		if (!shape)
			continue;

		const JPH::AABox joltBounds = body.GetWorldSpaceBounds();
		const AABB bounds{ math::FromJoltVec3(joltBounds.mMin), math::FromJoltVec3(joltBounds.mMax) };
		if (!camera.Intersects(viewProj, bounds))
			continue;

		const bool isHeightField = (shape->GetSubType() == JPH::EShapeSubType::HeightField);
		const float dist = DistanceToAABB(cameraPos, bounds);
		if (!isHeightField && dist >= kColliderMaxDist)
			continue;

		const float lineFade = isHeightField ? 1.0f : SmoothFade(dist, kColliderFadeStart, kColliderMaxDist);
		const float fillFade = isHeightField ? 1.0f : SmoothFade(dist, kColliderFillFadeStart, kColliderFillMaxDist);
		if (lineFade <= 0.01f)
			continue;

		const glm::vec3 baseColor = GetBodyDebugColor(body);
		const glm::vec4 lineColor(baseColor, 0.85f * lineFade);
		const glm::vec4 fillColor(baseColor, 0.14f * fillFade);

		DrawJoltShapeRecursive(
			renderer,
			camera,
			viewProj,
			shape,
			body.GetCenterOfMassTransform(),
			JPH::Vec3::sReplicate(1.0f),
			baseColor,
			lineColor,
			fillColor
		);
	}

	physicsSystem.DrawConstraints(&m_JoltDebugRenderer);

	auto view = scene.GetRegistry().view<CharacterBodyComponent>();
	for (auto e : view)
	{
		if (!scene.IsEntityActive(e))
			continue;

		auto& cb = view.get<CharacterBodyComponent>(e);
		if (!cb.character)
			continue;

		JPH::ShapeRefC shape = cb.character->GetShape();
		if (!shape)
			continue;

		const JPH::RMat44 comTransform = cb.character->GetCenterOfMassTransform();
		const JPH::AABox joltBounds = shape->GetWorldSpaceBounds(comTransform, JPH::Vec3::sReplicate(1.0f));
		const AABB bounds{ math::FromJoltVec3(joltBounds.mMin), math::FromJoltVec3(joltBounds.mMax) };
		if (!camera.Intersects(viewProj, bounds))
			continue;

		const float dist = DistanceToAABB(cameraPos, bounds);
		if (dist >= kColliderMaxDist)
			continue;

		const float lineFade = SmoothFade(dist, kColliderFadeStart, kColliderMaxDist);
		const float fillFade = SmoothFade(dist, kColliderFillFadeStart, kColliderFillMaxDist);
		const glm::vec3 baseColor(1.0f, 0.88f, 0.28f);
		const glm::vec4 lineColor(baseColor, 0.90f * lineFade);
		const glm::vec4 fillColor(baseColor, 0.16f * fillFade);

		DrawJoltShapeRecursive(
			renderer,
			camera,
			viewProj,
			shape.GetPtr(),
			comTransform,
			JPH::Vec3::sReplicate(1.0f),
			baseColor,
			lineColor,
			fillColor
		);
	}
}

} // namespace rv::Physics
