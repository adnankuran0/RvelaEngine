#include "rvelapch.h"
#define GLM_FORCE_INTRINSICS
#include "RvelaMath.h"
#include <glm/gtc/quaternion.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>

namespace rv::math {

void DecomposeToQuat(const glm::mat4& transform,
    glm::vec3& outScale, glm::quat& outRotation, glm::vec3& outTranslation)
{
    outTranslation = glm::vec3(transform[3]);

    glm::vec3 col0(transform[0]);
    glm::vec3 col1(transform[1]);
    glm::vec3 col2(transform[2]);

    float sx = glm::length(col0);
    float sy = glm::length(col1);
    float sz = glm::length(col2);

    glm::mat3 rotMat(1.0f);
    if (sx > 1e-6f) rotMat[0] = col0 / sx;
    if (sy > 1e-6f) rotMat[1] = col1 / sy;
    if (sz > 1e-6f) rotMat[2] = col2 / sz;

    if (glm::determinant(rotMat) < 0.0f)
    {
        rotMat[0] = -rotMat[0];
        sx = -sx;
    }

    outScale = glm::vec3(sx, sy, sz);
    outRotation = glm::normalize(glm::quat_cast(rotMat));
}

void DecomposeToEulerAngles(const glm::mat4& worldMatrix,
    glm::vec3& scale, glm::vec3& rotationDegrees, glm::vec3& translation)
{
    glm::vec3 skew;
    glm::vec4 perspective;
    glm::quat orientation;
    glm::decompose(worldMatrix, scale, orientation, translation, skew, perspective);
    rotationDegrees = glm::degrees(glm::eulerAngles(orientation));
}

glm::quat EulerToQuat(const glm::vec3& eulerDegrees)
{
    glm::vec3 radians = glm::radians(eulerDegrees);
    return glm::quat(radians);
}

glm::vec3 QuatToEuler(const glm::quat& q)
{
    return glm::degrees(glm::eulerAngles(q));
}

float SmoothStep(float edge0, float edge1, float x)
{
    if (edge0 == edge1)
        return x < edge0 ? 0.0f : 1.0f;
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float HaltonSequence(uint32_t index, uint32_t base)
{
    if (base <= 1)
        return 0.0f;

    float f = 1.0f;
    float r = 0.0f;
    uint32_t i = index;
    while (i > 0)
    {
        f /= static_cast<float>(base);
        r += f * static_cast<float>(i % base);
        i /= base;
    }
    return r;
}

}
