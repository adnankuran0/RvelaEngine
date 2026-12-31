#pragma once
#include <glm/gtc/matrix_transform.hpp>
#include "Math/AABB.h"
#include "Math/Frustum.h"

namespace rv {

class Camera
{
public:

    enum class Projection
    {
        Perspective,
        Orthographic
    };

    virtual ~Camera() = default;

    glm::mat4 GetProjectionMatrix();
    template<typename T>
    static void ApplyProjectionJitter(glm::mat<4, 4, T>& projection, glm::vec2 jitter)
    {
        for (int column = 0; column < 4; ++column)
        {
            projection[column][0] -= T(jitter.x) * projection[column][3];
            projection[column][1] -= T(jitter.y) * projection[column][3];
        }
    }

    glm::mat4 GetViewMatrix();
    float GetAspectRatio();
    bool Intersects(const AABB& AABB);
    bool Intersects(const glm::mat4& projView, const AABB& AABB);
    void UpdateFrustum();
   
    Frustum frustum{};
    glm::vec3 Position{};
    glm::vec3 Velocity = { 0.0f, 0.0f, 0.0f };
    glm::vec3 prevPosition = { 0.0f, 0.0f, 0.0f };
    bool prevPosValid = false;
    glm::mat4 prevViewProj = glm::mat4(1.0f);
    bool prevViewProjValid = false;
    glm::vec2 jitterOffset = { 0.0f, 0.0f };
    glm::vec2 prevJitterOffset = { 0.0f, 0.0f };
    uint32_t jitterIndex = 0;
    void ResetMotion()
    {
        prevViewProjValid = false;
        prevPosValid = false;
        jitterOffset = { 0.0f, 0.0f };
        prevJitterOffset = { 0.0f, 0.0f };
        jitterIndex = 0;
    }
    glm::vec3 Front{ 0.0f, 0.0f, -1.0f };
    glm::vec3 Up{ 0.0f, 1.0f, 0.0f };
    glm::vec3 Right{1.0f,0.0f,0.0f};
    glm::vec3 WorldUp{ 0.0f, 1.0f, 0.0f};
    float FOV = 60.0f;
    float OrthoSize = 10.0f;
    float NearClip = 0.1f;
    float FarClip = 1000.0f;
    float LODBias = 1.0f;
    int width = 1920;
    int height = 1080;
    Projection ProjectionType = Projection::Perspective;
};

}
