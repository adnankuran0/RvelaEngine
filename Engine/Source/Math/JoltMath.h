#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "Jolt/Jolt.h"
#include "Jolt/Core/Color.h"
#include "Jolt/Math/MathTypes.h"

namespace rv::math {

inline JPH::Vec3 ToJoltVec3(const glm::vec3& v)
{
    return JPH::Vec3(v.x, v.y, v.z);
}

inline JPH::RVec3 ToJoltRVec3(const glm::vec3& v)
{
    return JPH::RVec3(static_cast<JPH::Real>(v.x), static_cast<JPH::Real>(v.y), static_cast<JPH::Real>(v.z));
}

inline JPH::Quat ToJoltQuat(const glm::quat& q)
{
    return JPH::Quat(q.x, q.y, q.z, q.w);
}

inline glm::vec3 FromJoltVec3(const JPH::Vec3& v)
{
    return glm::vec3(v.GetX(), v.GetY(), v.GetZ());
}

inline glm::vec3 FromJoltRVec3(const JPH::RVec3& v)
{
    return glm::vec3(static_cast<float>(v.GetX()), static_cast<float>(v.GetY()), static_cast<float>(v.GetZ()));
}

inline glm::quat FromJoltQuat(const JPH::Quat& q)
{
    return glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ());
}

inline glm::vec4 FromJoltColor(const JPH::Color& c)
{
    return glm::vec4(c.r, c.g, c.b, c.a);
}

inline glm::vec3 FromJoltFloat3(const JPH::Float3& v)
{
    return glm::vec3(v.x, v.y, v.z);
}

inline glm::mat4 FromJoltMat44(const JPH::RMat44& m)
{
    glm::mat4 result;
    for (int col = 0; col < 4; col++)
        for (int row = 0; row < 4; row++)
            result[col][row] = m.GetColumn4(col)[row];
    return result;
}

}
