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
    void ResetMotion() { prevViewProjValid = false; prevPosValid = false; }
    glm::vec3 Front{ 0.0f, 0.0f, -1.0f };
    glm::vec3 Up{ 0.0f, 1.0f, 0.0f };
    glm::vec3 Right{1.0f,0.0f,0.0f};
    glm::vec3 WorldUp{ 0.0f, 1.0f, 0.0f};
    float FOV{ 60.0f };
    float OrthoSize{ 10.0f };
    float NearClip{ 0.1f };
    float FarClip{ 1000.0f };
    float LODBias{ 1.0f };
    int width{ 1920 };
    int height{ 1080 };
    Projection ProjectionType = Projection::Perspective;
};

}
