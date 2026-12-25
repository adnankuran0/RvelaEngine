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
#include "Physics/CollisionInfo.h"
#include "Physics/UserData.h"
#include "Scene/Entity.h"
#include "Core/Engine.h"
#include "Script/ComponentHandle.h"
#include "Math/RvelaMath.h"
#include "Core/ProjectManager.h"

#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>

using RigidbodyHandle = rv::ComponentHandle<rv::RigidbodyComponent>;
using CharacterBodyHandle = rv::ComponentHandle<rv::CharacterBodyComponent>;
using CapsuleColliderHandle = rv::ComponentHandle<rv::CapsuleColliderComponent>;
using BoxColliderHandle = rv::ComponentHandle<rv::BoxColliderComponent>;
using SphereColliderHandle = rv::ComponentHandle<rv::SphereColliderComponent>;
using PhysicsConstraintHandle = rv::ComponentHandle<rv::PhysicsConstraintComponent>;

using namespace rv::Physics;

namespace {

struct ConstraintHandle
{
	uint64_t id = 0;

	bool IsValid() const {
		if (id == 0) return false;
		auto* engine = rv::Engine::Get();
		if (!engine) return false;
		return engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().IsConstraintEnabled(id);
	}

	void Destroy() {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().DestroyConstraint(id);
			id = 0;
		}
	}

	void SetEnabled(bool enabled) {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().SetConstraintEnabled(id, enabled);
		}
	}

	bool IsEnabled() const {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				return engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().IsConstraintEnabled(id);
		}
		return false;
	}

	void SetHingeLimits(float minAngle, float maxAngle) {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().SetHingeLimits(id, minAngle, maxAngle);
		}
	}

	void SetHingeMotor(bool enabled, float targetVelocity, float maxTorque) {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().SetHingeMotor(id, enabled, targetVelocity, maxTorque);
		}
	}

	float GetHingeAngle() const {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				return engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().GetHingeAngle(id);
		}
		return 0.0f;
	}

	void SetSliderLimits(float minLimit, float maxLimit) {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().SetSliderLimits(id, minLimit, maxLimit);
		}
	}

	void SetSliderMotor(bool enabled, float targetVelocity, float maxForce) {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().SetSliderMotor(id, enabled, targetVelocity, maxForce);
		}
	}

	float GetSliderPosition() const {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				return engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().GetSliderPosition(id);
		}
		return 0.0f;
	}

	void SetDistanceRange(float minDistance, float maxDistance) {
		if (id != 0) {
			auto* engine = rv::Engine::Get();
			if (engine)
				engine->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld().SetDistanceRange(id, minDistance, maxDistance);
		}
	}
};

static void ExtractIgnoredEntities(const sol::object& obj, std::vector<entt::entity>& outIgnored)
{
	if (!obj.valid() || obj.is<sol::nil_t>()) return;

	if (obj.is<rv::Entity>())
	{
		rv::Entity e = obj.as<rv::Entity>();
		if (e.IsValid()) outIgnored.push_back(e.GetHandle());
		return;
	}
	if (obj.is<entt::entity>())
	{
		entt::entity e = obj.as<entt::entity>();
		if (e != entt::null) outIgnored.push_back(e);
		return;
	}
	if (obj.is<sol::table>())
	{
		sol::table t = obj.as<sol::table>();
		for (const auto& pair : t)
		{
			if (pair.second.is<rv::Entity>())
			{
				rv::Entity e = pair.second.as<rv::Entity>();
				if (e.IsValid()) outIgnored.push_back(e.GetHandle());
			}
			else if (pair.second.is<entt::entity>())
			{
				entt::entity e = pair.second.as<entt::entity>();
				if (e != entt::null) outIgnored.push_back(e);
			}
		}
	}
}

static bool ExtractVec3FromObject(const sol::object& obj, glm::vec3& out)
{
	if (!obj.valid() || obj.is<sol::nil_t>()) return false;
	if (obj.is<glm::vec3>())
	{
		out = obj.as<glm::vec3>();
		return true;
	}
	if (obj.is<sol::table>())
	{
		sol::table t = obj.as<sol::table>();
		auto x = t["x"];
		auto y = t["y"];
		auto z = t["z"];
		if (x.valid() && y.valid() && z.valid() && x.get_type() == sol::type::number)
		{
			out.x = x.get<float>();
			out.y = y.get<float>();
			out.z = z.get<float>();
			return true;
		}
	}
	return false;
}

static bool ExtractFloatFromObject(const sol::object& obj, float& out)
{
	if (!obj.valid() || obj.is<sol::nil_t>()) return false;
	if (obj.is<float>())
	{
		out = obj.as<float>();
		return true;
	}
	if (obj.is<double>())
	{
		out = static_cast<float>(obj.as<double>());
		return true;
	}
	if (obj.is<int>())
	{
		out = static_cast<float>(obj.as<int>());
		return true;
	}
	return false;
}

static bool ParseRaycastOptions(sol::variadic_args va, RaycastOptions& opts)
{
	if (va.size() == 0)
	{
		LOG_ERROR("[Physics.Raycast] RaycastOptions table is required. Usage: Physics.Raycast({{ origin = Vec3, dir = Vec3, maxDistance = 50.0 }})");
		return false;
	}

	size_t offset = 0;
	sol::object first = va[0];

	if (first.is<sol::table>())
	{
		sol::table t = first.as<sol::table>();
		if (t["Raycast"].valid() && t["Raycast"].get_type() == sol::type::function)
		{
			offset = 1;
		}
	}

	if (va.size() <= offset)
	{
		LOG_ERROR("[Physics.Raycast] RaycastOptions is required. Usage: Physics.Raycast(options) or Physics.Raycast({{ origin = Vec3, dir = Vec3 }})");
		return false;
	}

	if (va[offset].is<RaycastOptions>())
	{
		opts = va[offset].as<RaycastOptions>();
		return true;
	}
	if (va[offset].is<RaycastOptions*>())
	{
		opts = *va[offset].as<RaycastOptions*>();
		return true;
	}

	if (!va[offset].is<sol::table>())
	{
		LOG_ERROR("[Physics.Raycast] RaycastOptions instance or table expected. Usage: Physics.Raycast(options) or Physics.Raycast({{ origin = Vec3, dir = Vec3 }})");
		return false;
	}

	sol::table t = va[offset].as<sol::table>();

	bool hasOrigin = false;
	if (t["origin"].valid() && t["origin"].get_type() != sol::type::nil) hasOrigin = ExtractVec3FromObject(t["origin"], opts.origin);
	else if (t["start"].valid() && t["start"].get_type() != sol::type::nil) hasOrigin = ExtractVec3FromObject(t["start"], opts.origin);

	if (!hasOrigin)
	{
		LOG_ERROR("[Physics.Raycast] Missing required field 'origin' or 'start'.");
		return false;
	}

	bool hasDir = false;
	if (t["dir"].valid() && t["dir"].get_type() != sol::type::nil) hasDir = ExtractVec3FromObject(t["dir"], opts.direction);
	else if (t["direction"].valid() && t["direction"].get_type() != sol::type::nil) hasDir = ExtractVec3FromObject(t["direction"], opts.direction);

	if (!hasDir)
	{
		LOG_ERROR("[Physics.Raycast] Missing required field 'dir' or 'direction'.");
		return false;
	}

	if (t["maxDistance"].valid() && t["maxDistance"].get_type() != sol::type::nil) ExtractFloatFromObject(t["maxDistance"], opts.maxDistance);
	else if (t["maxDist"].valid() && t["maxDist"].get_type() != sol::type::nil) ExtractFloatFromObject(t["maxDist"], opts.maxDistance);
	else if (t["distance"].valid() && t["distance"].get_type() != sol::type::nil) ExtractFloatFromObject(t["distance"], opts.maxDistance);

	if (t["hitInside"].valid() && t["hitInside"].is<bool>()) opts.hitInside = t["hitInside"].get<bool>();

	if (t["ignore"].valid() && t["ignore"].get_type() != sol::type::nil) ExtractIgnoredEntities(t["ignore"], opts.ignoredEntities);
	else if (t["exclude"].valid() && t["exclude"].get_type() != sol::type::nil) ExtractIgnoredEntities(t["exclude"], opts.ignoredEntities);
	else if (t["ignoredEntities"].valid() && t["ignoredEntities"].get_type() != sol::type::nil) ExtractIgnoredEntities(t["ignoredEntities"], opts.ignoredEntities);

	if (t["layerMask"].valid() && t["layerMask"].is<uint32_t>()) opts.layerMask = t["layerMask"].get<uint32_t>();
	else if (t["mask"].valid() && t["mask"].is<uint32_t>()) opts.layerMask = t["mask"].get<uint32_t>();

	return true;
}

static rv::RigidbodyComponent* GetRigidbodyFromObject(const sol::object& obj)
{
	if (!obj.valid() || obj.is<sol::nil_t>()) return nullptr;
	if (obj.is<RigidbodyHandle>()) {
		auto h = obj.as<RigidbodyHandle>();
		return h.Get();
	}
	if (obj.is<rv::Entity>()) {
		auto e = obj.as<rv::Entity>();
		if (e.IsValid() && e.HasComponent<rv::RigidbodyComponent>())
			return &e.GetComponent<rv::RigidbodyComponent>();
	}
	return nullptr;
}

}

void rv::LuaBindings::RegisterPhysicsAPI(sol::state& lua)
{
	lua.new_enum<MotionType>("MotionType", {
		{ "Static",    MotionType::STATIC    },
		{ "Kinematic", MotionType::KINEMATIC },
		{ "Dynamic",   MotionType::DYNAMIC   }
	});

	lua.new_enum<ConstraintType>("ConstraintType", {
		{ "Fixed",    ConstraintType::Fixed },
		{ "Point",    ConstraintType::Point },
		{ "Distance", ConstraintType::Distance },
		{ "Hinge",    ConstraintType::Hinge },
		{ "Slider",   ConstraintType::Slider },
		{ "Cone",     ConstraintType::Cone }
	});

	lua.new_enum<ConstraintSpace>("ConstraintSpace", {
		{ "WorldSpace", ConstraintSpace::WorldSpace },
		{ "LocalSpace", ConstraintSpace::LocalSpace }
	});

	lua.new_usertype<CollisionInfo>("CollisionInfo",
		"point", sol::property([](CollisionInfo& ci) { return ci.collision.point; }),
		"normal", sol::property([](CollisionInfo& ci) { return ci.collision.normal; }),
		"other", sol::property([](CollisionInfo& ci) -> Entity& { return ci.other; }),
		"isTrigger", sol::property([](CollisionInfo& ci) { return ci.isTrigger; })
	);

	lua.new_usertype<RaycastResult>("RaycastResult",
		"hit", &RaycastResult::hit,
		"distance", &RaycastResult::distance,
		"fraction", &RaycastResult::fraction,
		"point", &RaycastResult::point,
		"normal", &RaycastResult::normal,
		"bodyId", &RaycastResult::bodyId,
		"entity", sol::property(
			[](RaycastResult& r) -> Entity { return Entity(r.entity, &Engine::Get()->GetActiveScene()); }
		)
	);
	lua["ShapeCastResult"] = lua["RaycastResult"];

	lua.new_usertype<RaycastOptions>("RaycastOptions",
		sol::constructors<
			RaycastOptions(),
			RaycastOptions(const glm::vec3&, const glm::vec3&),
			RaycastOptions(const glm::vec3&, const glm::vec3&, float),
			RaycastOptions(const glm::vec3&, const glm::vec3&, float, bool)
		>(),
		"origin", &RaycastOptions::origin,
		"start", &RaycastOptions::origin,
		"dir", &RaycastOptions::direction,
		"direction", &RaycastOptions::direction,
		"maxDistance", &RaycastOptions::maxDistance,
		"maxDist", &RaycastOptions::maxDistance,
		"distance", &RaycastOptions::maxDistance,
		"hitInside", &RaycastOptions::hitInside,
		"layerMask", &RaycastOptions::layerMask,
		"mask", &RaycastOptions::layerMask,
		"ignore", sol::property(
			[](const RaycastOptions& o) -> const std::vector<entt::entity>& { return o.ignoredEntities; },
			[](RaycastOptions& o, sol::object obj) { o.ignoredEntities.clear(); ExtractIgnoredEntities(obj, o.ignoredEntities); }
		),
		"exclude", sol::property(
			[](const RaycastOptions& o) -> const std::vector<entt::entity>& { return o.ignoredEntities; },
			[](RaycastOptions& o, sol::object obj) { o.ignoredEntities.clear(); ExtractIgnoredEntities(obj, o.ignoredEntities); }
		)
	);

	lua.new_usertype<ConstraintHandle>("ConstraintHandle",
		"id", &ConstraintHandle::id,
		"IsValid", &ConstraintHandle::IsValid,
		"Destroy", &ConstraintHandle::Destroy,
		"enabled", sol::property(&ConstraintHandle::IsEnabled, &ConstraintHandle::SetEnabled),
		"SetEnabled", &ConstraintHandle::SetEnabled,
		"IsEnabled", &ConstraintHandle::IsEnabled,
		"SetHingeLimits", &ConstraintHandle::SetHingeLimits,
		"SetHingeMotor", &ConstraintHandle::SetHingeMotor,
		"GetHingeAngle", &ConstraintHandle::GetHingeAngle,
		"SetSliderLimits", &ConstraintHandle::SetSliderLimits,
		"SetSliderMotor", &ConstraintHandle::SetSliderMotor,
		"GetSliderPosition", &ConstraintHandle::GetSliderPosition,
		"SetDistanceRange", &ConstraintHandle::SetDistanceRange
	);

	auto GetPW = []() -> PhysicsWorld& {
		return Engine::Get()->GetActiveScene().GetPhysicsSystem().GetPhysicsWorld();
	};

	RegisterPhysicsComponentBindings(lua);

	auto physicsTable = lua.create_named_table("Physics");

	physicsTable["Raycast"] = [=](sol::variadic_args va) -> RaycastResult {
		RaycastOptions opts;
		if (!ParseRaycastOptions(va, opts))
			return RaycastResult{};
		return GetPW().Raycast(opts);
	};

	physicsTable["RaycastAll"] = [=](sol::variadic_args va) -> std::vector<RaycastResult> {
		RaycastOptions opts;
		if (!ParseRaycastOptions(va, opts))
			return std::vector<RaycastResult>{};
		return GetPW().RaycastAll(opts);
	};

	physicsTable["SphereCast"] = [=](sol::variadic_args va) -> ShapeCastResult {
		glm::vec3 start(0.0f);
		float radius = 0.5f;
		glm::vec3 dir(0.0f, -1.0f, 0.0f);
		float maxDist = 1000.0f;
		bool hitInside = false;
		std::vector<entt::entity> ignored;

		if (va.size() > 0 && va[0].is<sol::table>()) {
			sol::table t = va[0].as<sol::table>();
			if (t["start"].valid()) start = t["start"];
			else if (t["origin"].valid()) start = t["origin"];
			if (t["radius"].valid()) radius = t["radius"];
			if (t["direction"].valid()) dir = t["direction"];
			else if (t["dir"].valid()) dir = t["dir"];
			if (t["maxDistance"].valid()) maxDist = t["maxDistance"];
			else if (t["maxDist"].valid()) maxDist = t["maxDist"];
			if (t["hitInside"].valid()) hitInside = t["hitInside"];
			if (t["exclude"].valid()) ExtractIgnoredEntities(t["exclude"], ignored);
			else if (t["ignore"].valid()) ExtractIgnoredEntities(t["ignore"], ignored);
		}
		else {
			if (va.size() >= 1 && va[0].is<glm::vec3>()) start = va[0].as<glm::vec3>();
			if (va.size() >= 2 && va[1].is<float>()) radius = va[1].as<float>();
			if (va.size() >= 3 && va[2].is<glm::vec3>()) dir = va[2].as<glm::vec3>();
			if (va.size() >= 4 && va[3].is<float>()) maxDist = va[3].as<float>();
			if (va.size() >= 5 && va[4].is<bool>()) hitInside = va[4].as<bool>();
			if (va.size() >= 6) ExtractIgnoredEntities(va[5], ignored);
		}
		return GetPW().SphereCast(start, radius, dir, maxDist, hitInside, ignored);
	};

	physicsTable["SphereCastAll"] = [=](sol::variadic_args va) -> std::vector<ShapeCastResult> {
		glm::vec3 start(0.0f);
		float radius = 0.5f;
		glm::vec3 dir(0.0f, -1.0f, 0.0f);
		float maxDist = 1000.0f;
		bool hitInside = false;
		std::vector<entt::entity> ignored;

		if (va.size() > 0 && va[0].is<sol::table>()) {
			sol::table t = va[0].as<sol::table>();
			if (t["start"].valid()) start = t["start"];
			else if (t["origin"].valid()) start = t["origin"];
			if (t["radius"].valid()) radius = t["radius"];
			if (t["direction"].valid()) dir = t["direction"];
			else if (t["dir"].valid()) dir = t["dir"];
			if (t["maxDistance"].valid()) maxDist = t["maxDistance"];
			else if (t["maxDist"].valid()) maxDist = t["maxDist"];
			if (t["hitInside"].valid()) hitInside = t["hitInside"];
			if (t["exclude"].valid()) ExtractIgnoredEntities(t["exclude"], ignored);
			else if (t["ignore"].valid()) ExtractIgnoredEntities(t["ignore"], ignored);
		}
		else {
			if (va.size() >= 1 && va[0].is<glm::vec3>()) start = va[0].as<glm::vec3>();
			if (va.size() >= 2 && va[1].is<float>()) radius = va[1].as<float>();
			if (va.size() >= 3 && va[2].is<glm::vec3>()) dir = va[2].as<glm::vec3>();
			if (va.size() >= 4 && va[3].is<float>()) maxDist = va[3].as<float>();
			if (va.size() >= 5 && va[4].is<bool>()) hitInside = va[4].as<bool>();
			if (va.size() >= 6) ExtractIgnoredEntities(va[5], ignored);
		}
		return GetPW().SphereCastAll(start, radius, dir, maxDist, hitInside, ignored);
	};

	physicsTable["BoxCast"] = [=](sol::variadic_args va) -> ShapeCastResult {
		glm::vec3 start(0.0f);
		glm::vec3 halfExtent(0.5f);
		glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 dir(0.0f, -1.0f, 0.0f);
		float maxDist = 1000.0f;
		bool hitInside = false;
		std::vector<entt::entity> ignored;

		if (va.size() > 0 && va[0].is<sol::table>()) {
			sol::table t = va[0].as<sol::table>();
			if (t["start"].valid()) start = t["start"];
			else if (t["origin"].valid()) start = t["origin"];
			if (t["halfExtent"].valid()) halfExtent = t["halfExtent"];
			else if (t["size"].valid()) halfExtent = t["size"].get<glm::vec3>() * 0.5f;
			if (t["rotation"].valid()) rot = t["rotation"];
			else if (t["rot"].valid()) rot = t["rot"];
			if (t["direction"].valid()) dir = t["direction"];
			else if (t["dir"].valid()) dir = t["dir"];
			if (t["maxDistance"].valid()) maxDist = t["maxDistance"];
			else if (t["maxDist"].valid()) maxDist = t["maxDist"];
			if (t["hitInside"].valid()) hitInside = t["hitInside"];
			if (t["exclude"].valid()) ExtractIgnoredEntities(t["exclude"], ignored);
			else if (t["ignore"].valid()) ExtractIgnoredEntities(t["ignore"], ignored);
		}
		else {
			if (va.size() >= 1 && va[0].is<glm::vec3>()) start = va[0].as<glm::vec3>();
			if (va.size() >= 2 && va[1].is<glm::vec3>()) halfExtent = va[1].as<glm::vec3>();
			if (va.size() >= 3 && va[2].is<glm::quat>()) rot = va[2].as<glm::quat>();
			if (va.size() >= 4 && va[3].is<glm::vec3>()) dir = va[3].as<glm::vec3>();
			if (va.size() >= 5 && va[4].is<float>()) maxDist = va[4].as<float>();
			if (va.size() >= 6 && va[5].is<bool>()) hitInside = va[5].as<bool>();
			if (va.size() >= 7) ExtractIgnoredEntities(va[6], ignored);
		}
		return GetPW().BoxCast(start, halfExtent, rot, dir, maxDist, hitInside, ignored);
	};

	physicsTable["BoxCastAll"] = [=](sol::variadic_args va) -> std::vector<ShapeCastResult> {
		glm::vec3 start(0.0f);
		glm::vec3 halfExtent(0.5f);
		glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 dir(0.0f, -1.0f, 0.0f);
		float maxDist = 1000.0f;
		bool hitInside = false;
		std::vector<entt::entity> ignored;

		if (va.size() > 0 && va[0].is<sol::table>()) {
			sol::table t = va[0].as<sol::table>();
			if (t["start"].valid()) start = t["start"];
			else if (t["origin"].valid()) start = t["origin"];
			if (t["halfExtent"].valid()) halfExtent = t["halfExtent"];
			else if (t["size"].valid()) halfExtent = t["size"].get<glm::vec3>() * 0.5f;
			if (t["rotation"].valid()) rot = t["rotation"];
			else if (t["rot"].valid()) rot = t["rot"];
			if (t["direction"].valid()) dir = t["direction"];
			else if (t["dir"].valid()) dir = t["dir"];
			if (t["maxDistance"].valid()) maxDist = t["maxDistance"];
			else if (t["maxDist"].valid()) maxDist = t["maxDist"];
			if (t["hitInside"].valid()) hitInside = t["hitInside"];
			if (t["exclude"].valid()) ExtractIgnoredEntities(t["exclude"], ignored);
			else if (t["ignore"].valid()) ExtractIgnoredEntities(t["ignore"], ignored);
		}
		else {
			if (va.size() >= 1 && va[0].is<glm::vec3>()) start = va[0].as<glm::vec3>();
			if (va.size() >= 2 && va[1].is<glm::vec3>()) halfExtent = va[1].as<glm::vec3>();
			if (va.size() >= 3 && va[2].is<glm::quat>()) rot = va[2].as<glm::quat>();
			if (va.size() >= 4 && va[3].is<glm::vec3>()) dir = va[3].as<glm::vec3>();
			if (va.size() >= 5 && va[4].is<float>()) maxDist = va[4].as<float>();
			if (va.size() >= 6 && va[5].is<bool>()) hitInside = va[5].as<bool>();
			if (va.size() >= 7) ExtractIgnoredEntities(va[6], ignored);
		}
		return GetPW().BoxCastAll(start, halfExtent, rot, dir, maxDist, hitInside, ignored);
	};

	physicsTable["CapsuleCast"] = [=](sol::variadic_args va) -> ShapeCastResult {
		glm::vec3 start(0.0f);
		float radius = 0.5f;
		float halfHeight = 1.0f;
		glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 dir(0.0f, -1.0f, 0.0f);
		float maxDist = 1000.0f;
		bool hitInside = false;
		std::vector<entt::entity> ignored;

		if (va.size() > 0 && va[0].is<sol::table>()) {
			sol::table t = va[0].as<sol::table>();
			if (t["start"].valid()) start = t["start"];
			else if (t["origin"].valid()) start = t["origin"];
			if (t["radius"].valid()) radius = t["radius"];
			if (t["halfHeight"].valid()) halfHeight = t["halfHeight"];
			if (t["rotation"].valid()) rot = t["rotation"];
			else if (t["rot"].valid()) rot = t["rot"];
			if (t["direction"].valid()) dir = t["direction"];
			else if (t["dir"].valid()) dir = t["dir"];
			if (t["maxDistance"].valid()) maxDist = t["maxDistance"];
			else if (t["maxDist"].valid()) maxDist = t["maxDist"];
			if (t["hitInside"].valid()) hitInside = t["hitInside"];
			if (t["exclude"].valid()) ExtractIgnoredEntities(t["exclude"], ignored);
			else if (t["ignore"].valid()) ExtractIgnoredEntities(t["ignore"], ignored);
		}
		else {
			if (va.size() >= 1 && va[0].is<glm::vec3>()) start = va[0].as<glm::vec3>();
			if (va.size() >= 2 && va[1].is<float>()) radius = va[1].as<float>();
			if (va.size() >= 3 && va[2].is<float>()) halfHeight = va[2].as<float>();
			if (va.size() >= 4 && va[3].is<glm::quat>()) rot = va[3].as<glm::quat>();
			if (va.size() >= 5 && va[4].is<glm::vec3>()) dir = va[4].as<glm::vec3>();
			if (va.size() >= 6 && va[5].is<float>()) maxDist = va[5].as<float>();
			if (va.size() >= 7 && va[6].is<bool>()) hitInside = va[6].as<bool>();
			if (va.size() >= 8) ExtractIgnoredEntities(va[7], ignored);
		}
		return GetPW().CapsuleCast(start, radius, halfHeight, rot, dir, maxDist, hitInside, ignored);
	};

	physicsTable["CapsuleCastAll"] = [=](sol::variadic_args va) -> std::vector<ShapeCastResult> {
		glm::vec3 start(0.0f);
		float radius = 0.5f;
		float halfHeight = 1.0f;
		glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 dir(0.0f, -1.0f, 0.0f);
		float maxDist = 1000.0f;
		bool hitInside = false;
		std::vector<entt::entity> ignored;

		if (va.size() > 0 && va[0].is<sol::table>()) {
			sol::table t = va[0].as<sol::table>();
			if (t["start"].valid()) start = t["start"];
			else if (t["origin"].valid()) start = t["origin"];
			if (t["radius"].valid()) radius = t["radius"];
			if (t["halfHeight"].valid()) halfHeight = t["halfHeight"];
			if (t["rotation"].valid()) rot = t["rotation"];
			else if (t["rot"].valid()) rot = t["rot"];
			if (t["direction"].valid()) dir = t["direction"];
			else if (t["dir"].valid()) dir = t["dir"];
			if (t["maxDistance"].valid()) maxDist = t["maxDistance"];
			else if (t["maxDist"].valid()) maxDist = t["maxDist"];
			if (t["hitInside"].valid()) hitInside = t["hitInside"];
			if (t["exclude"].valid()) ExtractIgnoredEntities(t["exclude"], ignored);
			else if (t["ignore"].valid()) ExtractIgnoredEntities(t["ignore"], ignored);
		}
		else {
			if (va.size() >= 1 && va[0].is<glm::vec3>()) start = va[0].as<glm::vec3>();
			if (va.size() >= 2 && va[1].is<float>()) radius = va[1].as<float>();
			if (va.size() >= 3 && va[2].is<float>()) halfHeight = va[2].as<float>();
			if (va.size() >= 4 && va[3].is<glm::quat>()) rot = va[3].as<glm::quat>();
			if (va.size() >= 5 && va[4].is<glm::vec3>()) dir = va[4].as<glm::vec3>();
			if (va.size() >= 6 && va[5].is<float>()) maxDist = va[5].as<float>();
			if (va.size() >= 7 && va[6].is<bool>()) hitInside = va[6].as<bool>();
			if (va.size() >= 8) ExtractIgnoredEntities(va[7], ignored);
		}
		return GetPW().CapsuleCastAll(start, radius, halfHeight, rot, dir, maxDist, hitInside, ignored);
	};

	physicsTable["CreateFixedConstraint"] = [=](sol::object bodyAObj, sol::optional<sol::object> bodyBObj, sol::optional<bool> autoDetect) -> ConstraintHandle {
		auto* a = GetRigidbodyFromObject(bodyAObj);
		auto* b = bodyBObj.has_value() ? GetRigidbodyFromObject(bodyBObj.value()) : nullptr;
		uint64_t id = GetPW().CreateFixedConstraint(a, b, autoDetect.value_or(true));
		return ConstraintHandle{ id };
	};

	physicsTable["CreatePointConstraint"] = [=](sol::object bodyAObj, sol::optional<sol::object> bodyBObj, sol::optional<glm::vec3> pivot, sol::optional<bool> worldSpace) -> ConstraintHandle {
		auto* a = GetRigidbodyFromObject(bodyAObj);
		auto* b = bodyBObj.has_value() ? GetRigidbodyFromObject(bodyBObj.value()) : nullptr;
		uint64_t id = GetPW().CreatePointConstraint(a, b, pivot.value_or(glm::vec3(0.0f)), worldSpace.value_or(true));
		return ConstraintHandle{ id };
	};

	physicsTable["CreateDistanceConstraint"] = [=](sol::object bodyAObj, sol::optional<sol::object> bodyBObj,
		sol::optional<glm::vec3> pointA, sol::optional<glm::vec3> pointB,
		sol::optional<float> minDistance, sol::optional<float> maxDistance,
		sol::optional<bool> worldSpace) -> ConstraintHandle {
		auto* a = GetRigidbodyFromObject(bodyAObj);
		auto* b = bodyBObj.has_value() ? GetRigidbodyFromObject(bodyBObj.value()) : nullptr;
		uint64_t id = GetPW().CreateDistanceConstraint(a, b,
			pointA.value_or(glm::vec3(0.0f)), pointB.value_or(glm::vec3(0.0f)),
			minDistance.value_or(-1.0f), maxDistance.value_or(-1.0f),
			worldSpace.value_or(true));
		return ConstraintHandle{ id };
	};

	physicsTable["CreateHingeConstraint"] = [=](sol::object bodyAObj, sol::optional<sol::object> bodyBObj,
		sol::optional<glm::vec3> pivot, sol::optional<glm::vec3> axis,
		sol::optional<float> minAngle, sol::optional<float> maxAngle,
		sol::optional<bool> worldSpace) -> ConstraintHandle {
		auto* a = GetRigidbodyFromObject(bodyAObj);
		auto* b = bodyBObj.has_value() ? GetRigidbodyFromObject(bodyBObj.value()) : nullptr;
		uint64_t id = GetPW().CreateHingeConstraint(a, b,
			pivot.value_or(glm::vec3(0.0f)), axis.value_or(glm::vec3(0.0f, 1.0f, 0.0f)),
			minAngle.value_or(-3.14159265f), maxAngle.value_or(3.14159265f),
			worldSpace.value_or(true));
		return ConstraintHandle{ id };
	};

	physicsTable["CreateSliderConstraint"] = [=](sol::object bodyAObj, sol::optional<sol::object> bodyBObj,
		sol::optional<glm::vec3> sliderAxis,
		sol::optional<float> minLimit, sol::optional<float> maxLimit,
		sol::optional<bool> worldSpace) -> ConstraintHandle {
		auto* a = GetRigidbodyFromObject(bodyAObj);
		auto* b = bodyBObj.has_value() ? GetRigidbodyFromObject(bodyBObj.value()) : nullptr;
		uint64_t id = GetPW().CreateSliderConstraint(a, b,
			sliderAxis.value_or(glm::vec3(1.0f, 0.0f, 0.0f)),
			minLimit.value_or(-100.0f), maxLimit.value_or(100.0f),
			worldSpace.value_or(true));
		return ConstraintHandle{ id };
	};

	physicsTable["CreateConeConstraint"] = [=](sol::object bodyAObj, sol::optional<sol::object> bodyBObj,
		sol::optional<glm::vec3> pivot, sol::optional<glm::vec3> axis,
		sol::optional<float> halfAngle, sol::optional<bool> worldSpace) -> ConstraintHandle {
		auto* a = GetRigidbodyFromObject(bodyAObj);
		auto* b = bodyBObj.has_value() ? GetRigidbodyFromObject(bodyBObj.value()) : nullptr;
		uint64_t id = GetPW().CreateConeConstraint(a, b,
			pivot.value_or(glm::vec3(0.0f)), axis.value_or(glm::vec3(0.0f, 1.0f, 0.0f)),
			halfAngle.value_or(0.785398f), worldSpace.value_or(true));
		return ConstraintHandle{ id };
	};

	physicsTable["DestroyConstraint"] = [=](sol::object constraintObj) -> bool {
		if (constraintObj.is<ConstraintHandle>()) {
			ConstraintHandle h = constraintObj.as<ConstraintHandle>();
			return GetPW().DestroyConstraint(h.id);
		}
		if (constraintObj.is<uint64_t>()) {
			return GetPW().DestroyConstraint(constraintObj.as<uint64_t>());
		}
		return false;
	};

	physicsTable["GetLayerName"] = [](uint32_t layer) -> std::string {
		auto activeProj = rv::ProjectManager::GetActiveProject();
		if (!activeProj) return "";
		if (layer == 0) return activeProj->GetSettings().GetPhysicsLayerNameByBit(0);
		return activeProj->GetSettings().GetPhysicsLayerName(layer);
	};

	physicsTable["GetLayerMask"] = [](sol::variadic_args va) -> uint32_t {
		auto activeProj = rv::ProjectManager::GetActiveProject();
		if (!activeProj || va.size() == 0) return 0;
		uint32_t mask = 0;
		for (auto item : va) {
			if (item.is<std::string>()) {
				mask |= activeProj->GetSettings().GetPhysicsLayerMask(item.as<std::string>());
			} else if (item.is<uint32_t>()) {
				uint32_t l = item.as<uint32_t>();
				if (l >= 1 && l <= 32) mask |= (1u << (l - 1));
				else if (l == 0) mask |= 1u;
			}
		}
		return mask;
	};
}
