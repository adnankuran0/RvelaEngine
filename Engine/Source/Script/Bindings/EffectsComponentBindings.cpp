#include "rvelapch.h"
#include "sol/sol.hpp"
#include "ComponentBindings.h"
#include "Scene/Components/ParticleEmitterComponent.h"
#include "Scene/Components/DecalComponent.h"
#include "Scene/Entity.h"
#include "Script/ComponentHandle.h"

using namespace rv;

using ParticleEmitterHandle = ComponentHandle<ParticleEmitterComponent>;
using DecalHandle = ComponentHandle<DecalComponent>;

void LuaBindings::RegisterEffectsComponents(sol::state& lua)
{
    lua.new_enum<ParticleEmitterShape>("ParticleEmitterShape", {
        { "Point", ParticleEmitterShape::Point },
        { "Sphere", ParticleEmitterShape::Sphere },
        { "SphereSurface", ParticleEmitterShape::SphereSurface },
        { "Box", ParticleEmitterShape::Box}
        });

    lua.new_usertype<ParticleEmitterHandle>("ParticleEmitterComponent",
        "IsValid", &ParticleEmitterHandle::IsValid,
        "emitting", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->emitting : false; },
            [](ParticleEmitterHandle& h, bool v) { if (auto* c = h.Get()) c->emitting = v; }
        ),
        "amount", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->amount : 0; },
            [](ParticleEmitterHandle& h, int v) { if (auto* c = h.Get()) c->amount = v; }
        ),
        "lifetime", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->lifetime : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->lifetime = v; }
        ),
        "oneShot", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->oneShot : false; },
            [](ParticleEmitterHandle& h, bool v) { if (auto* c = h.Get()) c->oneShot = v; }
        ),
        "speedScale", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->speedScale : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->speedScale = v; }
        ),
        "explosiveness", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->explosiveness : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->explosiveness = v; }
        ),
        "randomness", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->randomness : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->randomness = v; }
        ),
        "lifetimeRandomness", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->lifetimeRandomness : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->lifetimeRandomness = v; }
        ),
        "localCoords", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->localCoords : false; },
            [](ParticleEmitterHandle& h, bool v) { if (auto* c = h.Get()) c->localCoords = v; }
        ),
        "emitterShape", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->emitterShape : ParticleEmitterShape::Point; },
            [](ParticleEmitterHandle& h, ParticleEmitterShape v) { if (auto* c = h.Get()) c->emitterShape = v; }
        ),
        "shapeDimensions", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->shapeDimensions : glm::vec3(0.0f); },
            [](ParticleEmitterHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->shapeDimensions = v; }
        ),
        "direction", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->direction : glm::vec3(0.0f); },
            [](ParticleEmitterHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->direction = v; }
        ),
        "spread", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->spread : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->spread = v; }
        ),
        "gravity", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->gravity : glm::vec3(0.0f); },
            [](ParticleEmitterHandle& h, const glm::vec3& v) { if (auto* c = h.Get()) c->gravity = v; }
        ),
        "linearVelocityMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearVelocityMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearVelocityMin = v; }
        ),

        "linearVelocityMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearVelocityMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearVelocityMax = v; }
        ),

        "angularVelocityMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->angularVelocityMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->angularVelocityMin = v; }
        ),

        "angularVelocityMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->angularVelocityMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->angularVelocityMax = v; }
        ),
        "rotationMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->rotationMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->rotationMin = v; }
        ),
        "rotationMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->rotationMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->rotationMax = v; }
        ),
        "linearAccelMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearAccelMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearAccelMin = v; }
        ),

        "linearAccelMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->linearAccelMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->linearAccelMax = v; }
        ),
        "dampingMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->dampingMin : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->dampingMin = v; }
        ),
        "dampingMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->dampingMax : 0.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->dampingMax = v; }
        ),
        "scaleMin", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->scaleMin : 1.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->scaleMin = v; }
        ),

        "scaleMax", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->scaleMax : 1.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->scaleMax = v; }
        ),

        "scaleEnd", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->scaleEnd : 1.0f; },
            [](ParticleEmitterHandle& h, float v) { if (auto* c = h.Get()) c->scaleEnd = v; }
        ),
        "startColor", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->startColor : glm::vec4(1.0f); },
            [](ParticleEmitterHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->startColor = v; }
        ),
        "endColor", sol::property(
            [](ParticleEmitterHandle& h) { return h.Get() ? h.Get()->endColor : glm::vec4(1.0f); },
            [](ParticleEmitterHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->endColor = v; }
        )
    );

    lua.new_usertype<DecalHandle>("DecalComponent",
        "IsValid", &DecalHandle::IsValid,
        "opacity", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->opacity : 1.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->opacity = v; }
        ),
        "color", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->color : glm::vec4(1.0f); },
            [](DecalHandle& h, const glm::vec4& v) { if (auto* c = h.Get()) c->color = v; }
        ),
        "angleCutoff", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->angleCutoff : 60.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->angleCutoff = v; }
        ),
        "renderOrder", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->renderOrder : 0; },
            [](DecalHandle& h, int v) { if (auto* c = h.Get()) c->renderOrder = v; }
        ),
        "lit", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->lit : true; },
            [](DecalHandle& h, bool v) { if (auto* c = h.Get()) c->lit = v; }
        ),
        "receiveShadows", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->receiveShadows : true; },
            [](DecalHandle& h, bool v) { if (auto* c = h.Get()) c->receiveShadows = v; }
        ),
        "upperFade", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->upperFade : 0.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->upperFade = v; }
        ),
        "lowerFade", sol::property(
            [](DecalHandle& h) { return h.Get() ? h.Get()->lowerFade : 0.0f; },
            [](DecalHandle& h, float v) { if (auto* c = h.Get()) c->lowerFade = v; }
        )
    );
}
