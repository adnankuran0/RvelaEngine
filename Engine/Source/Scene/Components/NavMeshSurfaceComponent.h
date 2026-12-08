#pragma once

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include "Navigation/NavMeshBuilder.h"

class dtNavMesh;
class dtNavMeshQuery;

namespace rv {

struct NavMeshSurfaceComponent
{
    NavMeshBuildConfig config;

    bool autoBakeOnPlay = true;
    bool drawDebugMesh = true;
    glm::vec4 debugColor{ 0.1f, 0.85f, 0.2f, 0.7f };

    NavMeshSurfaceComponent() = default;
    ~NavMeshSurfaceComponent();

    NavMeshSurfaceComponent(const NavMeshSurfaceComponent& other);
    NavMeshSurfaceComponent& operator=(const NavMeshSurfaceComponent& other);
    NavMeshSurfaceComponent(NavMeshSurfaceComponent&& other) noexcept;
    NavMeshSurfaceComponent& operator=(NavMeshSurfaceComponent&& other) noexcept;

    void SetBakedData(dtNavMesh* navMesh, dtNavMeshQuery* navQuery);
    void Clear();

    bool IsValid() const { return m_NavMesh != nullptr && m_NavQuery != nullptr && m_IsBaked; }
    bool IsBaked() const { return m_IsBaked; }

    dtNavMesh* GetNavMesh() const { return m_NavMesh; }
    dtNavMeshQuery* GetNavQuery() const { return m_NavQuery; }

    nlohmann::json Serialize() const;
    void Deserialize(const nlohmann::json& j);

private:
    void Cleanup();

    dtNavMesh* m_NavMesh = nullptr;
    dtNavMeshQuery* m_NavQuery = nullptr;
    bool m_IsBaked = false;
};

}
