#pragma once
#include "Animation/IPropertyTrack.h"
#include "Animation/AnimationTrack.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace rv::Animation {

enum class BoneTransformType
{
    Position,
    Rotation,
    Scale
};

template<typename T>
class BonePropertyTrack : public IPropertyTrack
{
public:
    AnimationTrack<T> track;
    BoneTransformType transformType = BoneTransformType::Rotation;

    PropertyType GetType() const override;

    float GetLastKeyframeTime() const override
    {
        return track.keyframes.empty() ? 0.0f : track.keyframes.back().time;
    }

    T Sample(float time) const
    {
        return track.Sample(time);
    }

    void Apply(entt::registry& reg, entt::entity targetEntity, float time) override
    {
        // Bone tracks are evaluated into runtime pose buffers by AnimationSystem.
    }

    std::shared_ptr<IPropertyTrack> Clone() const override
    {
        auto cloned = std::make_shared<BonePropertyTrack<T>>();
        cloned->targetPath = targetPath;
        cloned->propertyName = propertyName;
        cloned->transformType = transformType;
        cloned->track = track;
        return cloned;
    }
};

template<> inline PropertyType BonePropertyTrack<glm::vec3>::GetType() const { return PropertyType::BoneVec3; }
template<> inline PropertyType BonePropertyTrack<glm::quat>::GetType() const { return PropertyType::BoneQuat; }

}
