#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace rv {

enum class SpringColliderType : uint8_t
{
    Sphere = 0,
    Capsule = 1
};

enum class SpringBonePreset : uint8_t
{
    Custom = 0,
    Hair = 1,
    Cloth = 2,
    SoftBody = 3
};

struct SpringBoneGroup
{
    std::string name = "Spring Group";
    std::string bonePattern;
    bool enabled = true;
    bool includeChildren = true;

    float stiffness = 80.0f;
    float tipStiffnessScale = 1.0f;
    float damping = 8.0f;
    float inertia = 1.0f;
    float gravity = 9.81f;
    float maxAngleDeg = 45.0f;
    float collisionRadius = 0.03f;
    float tipLength = 0.1f;

    bool allowStretch = false;
    float maxStretch = 0.03f;

    void ApplyPreset(SpringBonePreset preset)
    {
        switch (preset)
        {
        case SpringBonePreset::Hair:
            stiffness = 28.0f;
            tipStiffnessScale = 0.45f;
            damping = 3.5f;
            inertia = 1.0f;
            gravity = 9.81f;
            maxAngleDeg = 60.0f;
            collisionRadius = 0.025f;
            tipLength = 0.16f;
            allowStretch = false;
            maxStretch = 0.0f;
            break;
        case SpringBonePreset::Cloth:
            stiffness = 70.0f;
            tipStiffnessScale = 0.5f;
            damping = 7.0f;
            inertia = 0.95f;
            gravity = 9.81f;
            maxAngleDeg = 35.0f;
            collisionRadius = 0.03f;
            tipLength = 0.10f;
            allowStretch = false;
            maxStretch = 0.0f;
            break;
        case SpringBonePreset::SoftBody:
            stiffness = 160.0f;
            tipStiffnessScale = 0.8f;
            damping = 10.0f;
            inertia = 0.4f;
            gravity = 1.5f;
            maxAngleDeg = 12.0f;
            collisionRadius = 0.0f;
            tipLength = 0.06f;
            allowStretch = false;
            maxStretch = 0.0f;
            break;
        case SpringBonePreset::Custom:
        default:
            break;
        }
    }

    static bool MatchBonePattern(const std::string& pattern, const std::string& boneName)
    {
        if (pattern.empty())
            return false;

        size_t p = 0;
        size_t s = 0;
        size_t starIdx = std::string::npos;
        size_t matchIdx = 0;

        while (s < boneName.size())
        {
            if (p < pattern.size() && pattern[p] == boneName[s])
            {
                ++p;
                ++s;
            }
            else if (p < pattern.size() && pattern[p] == '*')
            {
                starIdx = p;
                matchIdx = s;
                ++p;
            }
            else if (starIdx != std::string::npos)
            {
                p = starIdx + 1;
                ++matchIdx;
                s = matchIdx;
            }
            else
            {
                return false;
            }
        }

        while (p < pattern.size() && pattern[p] == '*')
            ++p;

        return p == pattern.size();
    }
};

struct SpringColliderConfig
{
    std::string name = "Collider";
    std::string boneName;
    SpringColliderType type = SpringColliderType::Sphere;
    glm::vec3 offset{ 0.0f };
    glm::vec3 endOffset{ 0.0f, 0.2f, 0.0f };
    float radius = 0.1f;
    bool enabled = true;
};

struct SpringBoneProfile
{
    bool enabled = true;
    std::vector<SpringBoneGroup> groups;
    std::vector<SpringColliderConfig> colliders;

    bool IsEmpty() const { return groups.empty() && colliders.empty(); }
    void Reset()
    {
        enabled = true;
        groups.clear();
        colliders.clear();
    }
};

}
