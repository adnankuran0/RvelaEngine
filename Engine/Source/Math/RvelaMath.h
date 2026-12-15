#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>

namespace rv::math {

void DecomposeToQuat(const glm::mat4& transform,
    glm::vec3& outScale, glm::quat& outRotation, glm::vec3& outTranslation);

void DecomposeToEulerAngles(const glm::mat4& worldMatrix,
    glm::vec3& scale, glm::vec3& rotationDegrees, glm::vec3& translation);

glm::quat EulerToQuat(const glm::vec3& eulerDegrees);
glm::vec3 QuatToEuler(const glm::quat& q);
float SmoothStep(float edge0, float edge1, float x);
float HaltonSequence(uint32_t index, uint32_t base);

}
