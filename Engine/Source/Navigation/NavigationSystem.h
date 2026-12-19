#pragma once

#include <utility>
#include <vector>
#include <glm/glm.hpp>
#include <entt/entt.h>

namespace rv {

class Scene;
struct NavMeshSurfaceComponent;

class NavigationSystem
{
public:
    explicit NavigationSystem(Scene& scene);
    ~NavigationSystem() = default;

    void OnStart();
    void OnStop();
    void Update(float dt);

    NavMeshSurfaceComponent* GetActiveSurface();

    std::vector<glm::vec3> FindPath(const glm::vec3& start, const glm::vec3& end);
    bool SamplePosition(const glm::vec3& pos, glm::vec3& outPos, const glm::vec3& extents = glm::vec3(2.0f, 4.0f, 2.0f));
    bool Raycast(const glm::vec3& start, const glm::vec3& end, glm::vec3& outHit);

    static bool BakeSurface(Scene& scene, NavMeshSurfaceComponent& surface);
    static std::vector<glm::vec3> FindPathOnSurface(const NavMeshSurfaceComponent& surface, const glm::vec3& start, const glm::vec3& end);
    static bool SamplePositionOnSurface(const NavMeshSurfaceComponent& surface, const glm::vec3& pos, glm::vec3& outPos, const glm::vec3& extents = glm::vec3(2.0f, 4.0f, 2.0f));
    static bool RaycastOnSurface(const NavMeshSurfaceComponent& surface, const glm::vec3& start, const glm::vec3& end, glm::vec3& outHit);
    static std::vector<std::pair<glm::vec3, glm::vec3>> GetDebugLines(const NavMeshSurfaceComponent& surface);
    static void DrawDebugSurface(const NavMeshSurfaceComponent& surface);

private:
    Scene& m_Scene;
};

}
