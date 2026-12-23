#include "rvelapch.h"
#include "NavigationSystem.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Scene/Scene.h"
#include "Scene/Entity.h"
#include "Scene/Systems/TransformSystem.h"
#include "Scene/Components/NavMeshSurfaceComponent.h"
#include "Scene/Components/NavMeshAgentComponent.h"
#include "Scene/Components/NavMeshObstacleComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/CharacterBodyComponent.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Asset/Types/MeshAsset.h"
#include "Physics/PhysicsSystem.h"
#include "Physics/PhysicsWorld.h"
#include "Renderer/DebugRenderer.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshQuery.h"
#include <glm/gtx/quaternion.hpp>
#include <algorithm>

namespace rv {

namespace
{
    constexpr glm::vec3 kUnitBoxCorners[8] = {
        { -1.0f, -1.0f, -1.0f }, {  1.0f, -1.0f, -1.0f },
        {  1.0f,  1.0f, -1.0f }, { -1.0f,  1.0f, -1.0f },
        { -1.0f, -1.0f,  1.0f }, {  1.0f, -1.0f,  1.0f },
        {  1.0f,  1.0f,  1.0f }, { -1.0f,  1.0f,  1.0f }
    };

    constexpr int kUnitBoxIndices[36] = {
        0, 2, 1,  0, 3, 2,  4, 5, 6,  4, 6, 7,
        0, 1, 5,  0, 5, 4,  2, 3, 7,  2, 7, 6,
        0, 4, 7,  0, 7, 3,  1, 2, 6,  1, 6, 5
    };

    void AppendBoxGeometry(
        const glm::mat4& worldMatrix,
        const glm::vec3& localCenter,
        const glm::vec3& halfExtents,
        unsigned char area,
        std::vector<float>& vertices,
        std::vector<int>& indices,
        std::vector<unsigned char>& areas)
    {
        int baseVertexIndex = static_cast<int>(vertices.size() / 3);
        for (int i = 0; i < 8; ++i)
        {
            glm::vec3 localPos = localCenter + kUnitBoxCorners[i] * halfExtents;
            glm::vec4 worldPos = worldMatrix * glm::vec4(localPos, 1.0f);
            vertices.push_back(worldPos.x);
            vertices.push_back(worldPos.y);
            vertices.push_back(worldPos.z);
        }

        for (int i = 0; i < 36; i += 3)
        {
            indices.push_back(baseVertexIndex + kUnitBoxIndices[i]);
            indices.push_back(baseVertexIndex + kUnitBoxIndices[i + 1]);
            indices.push_back(baseVertexIndex + kUnitBoxIndices[i + 2]);
            areas.push_back(area);
        }
    }

    void CollectSceneNavGeometry(
        Scene& scene,
        std::vector<float>& worldVertices,
        std::vector<int>& worldIndices,
        std::vector<unsigned char>& triangleAreas)
    {
        auto meshView = scene.GetRegistry().view<TransformComponent, MeshComponent>();
        for (auto entity : meshView)
        {
            if (!scene.IsEntityActive(entity))
                continue;

            bool isObstacle = false;
            if (scene.HasComponent<NavMeshObstacleComponent>(entity))
            {
                const auto& obs = scene.GetComponent<NavMeshObstacleComponent>(entity);
                if (!obs.affectNavMesh)
                    continue;
                if (!obs.isWalkable)
                    isObstacle = true;
            }

            if (scene.HasComponent<RigidbodyComponent>(entity))
            {
                const auto& rb = scene.GetComponent<RigidbodyComponent>(entity);
                if (rb.bodyType != Physics::MotionType::STATIC)
                    continue;
            }

            auto& transform = scene.GetComponent<TransformComponent>(entity);
            auto& meshComp = scene.GetComponent<MeshComponent>(entity);
            auto meshAsset = meshComp.GetMesh();
            if (!meshAsset || !meshAsset->IsValid())
                continue;

            const glm::mat4 worldMatrix = transform.GetWorldMatrix();
            const auto verts = meshAsset->GetVertices();
            const auto indices = meshAsset->GetIndices();
            int baseVertexIndex = static_cast<int>(worldVertices.size() / 3);

            for (const auto& v : verts)
            {
                glm::vec4 worldPos = worldMatrix * glm::vec4(v.position, 1.0f);
                worldVertices.push_back(worldPos.x);
                worldVertices.push_back(worldPos.y);
                worldVertices.push_back(worldPos.z);
            }

            const unsigned char triArea = isObstacle ? RC_NULL_AREA : RC_WALKABLE_AREA;
            for (size_t i = 0; i < indices.size(); i += 3)
            {
                worldIndices.push_back(baseVertexIndex + static_cast<int>(indices[i]));
                worldIndices.push_back(baseVertexIndex + static_cast<int>(indices[i + 1]));
                worldIndices.push_back(baseVertexIndex + static_cast<int>(indices[i + 2]));
                triangleAreas.push_back(triArea);
            }
        }

        auto obsBoxView = scene.GetRegistry().view<TransformComponent, BoxColliderComponent, NavMeshObstacleComponent>(entt::exclude<MeshComponent>);
        for (auto entity : obsBoxView)
        {
            if (!scene.IsEntityActive(entity))
                continue;

            const auto& obs = scene.GetComponent<NavMeshObstacleComponent>(entity);
            if (!obs.affectNavMesh)
                continue;

            auto& transform = scene.GetComponent<TransformComponent>(entity);
            auto& box = scene.GetComponent<BoxColliderComponent>(entity);
            const unsigned char triArea = obs.isWalkable ? RC_WALKABLE_AREA : RC_NULL_AREA;
            AppendBoxGeometry(transform.GetWorldMatrix(), box.GetOffset(), box.GetSize(), triArea, worldVertices, worldIndices, triangleAreas);
        }

        auto terrainView = scene.GetRegistry().view<TransformComponent, TerrainComponent>();
        for (auto entity : terrainView)
        {
            if (!scene.IsEntityActive(entity))
                continue;

            bool isObstacle = false;
            if (scene.HasComponent<NavMeshObstacleComponent>(entity))
            {
                const auto& obs = scene.GetComponent<NavMeshObstacleComponent>(entity);
                if (!obs.affectNavMesh)
                    continue;
                if (!obs.isWalkable)
                    isObstacle = true;
            }

            const auto& transform = scene.GetComponent<TransformComponent>(entity);
            const auto& terrain = scene.GetComponent<TerrainComponent>(entity);
            Ref<TerrainAsset> asset = terrain.GetTerrainAsset();
            if (!asset || !asset->IsValid())
                continue;

            const glm::mat4 worldMatrix = transform.GetWorldMatrix();
            const uint32_t quads = asset->GetQuadCountPerSide();
            if (quads == 0)
                continue;

            const uint32_t stride = std::max(1u, quads / 256u);
            const uint32_t gridQuads = std::max(1u, quads / stride);
            const uint32_t gridVerts = gridQuads + 1u;

            int baseVertexIndex = static_cast<int>(worldVertices.size() / 3);
            const float wWidth = asset->GetWorldWidth();
            const float wLength = asset->GetWorldLength();
            const float maxH = asset->GetMaxHeight();

            for (uint32_t gz = 0; gz < gridVerts; ++gz)
            {
                float v = static_cast<float>(gz) / static_cast<float>(gridQuads);
                for (uint32_t gx = 0; gx < gridVerts; ++gx)
                {
                    float u = static_cast<float>(gx) / static_cast<float>(gridQuads);
                    float h = asset->SampleNormalizedHeight(u, v) * maxH;
                    glm::vec3 localPos((u - 0.5f) * wWidth, h, (v - 0.5f) * wLength);
                    glm::vec4 worldPos = worldMatrix * glm::vec4(localPos, 1.0f);
                    worldVertices.push_back(worldPos.x);
                    worldVertices.push_back(worldPos.y);
                    worldVertices.push_back(worldPos.z);
                }
            }

            const unsigned char terrainArea = isObstacle ? RC_NULL_AREA : RC_WALKABLE_AREA;
            for (uint32_t gz = 0; gz < gridQuads; ++gz)
            {
                float vCenter = (static_cast<float>(gz) + 0.5f) / static_cast<float>(gridQuads);
                for (uint32_t gx = 0; gx < gridQuads; ++gx)
                {
                    float uCenter = (static_cast<float>(gx) + 0.5f) / static_cast<float>(gridQuads);
                    if (asset->IsHoleAtUV(uCenter, vCenter))
                        continue;

                    int v00 = baseVertexIndex + static_cast<int>(gz * gridVerts + gx);
                    int v10 = v00 + 1;
                    int v01 = baseVertexIndex + static_cast<int>((gz + 1) * gridVerts + gx);
                    int v11 = v01 + 1;

                    worldIndices.push_back(v00);
                    worldIndices.push_back(v01);
                    worldIndices.push_back(v10);
                    triangleAreas.push_back(terrainArea);

                    worldIndices.push_back(v10);
                    worldIndices.push_back(v01);
                    worldIndices.push_back(v11);
                    triangleAreas.push_back(terrainArea);
                }
            }

            const auto& treeProtos = asset->GetTreePrototypes();
            const auto& treeInstances = asset->GetTreeInstances();
            if (!treeProtos.empty() && !treeInstances.empty())
            {
                for (const auto& inst : treeInstances)
                {
                    if (inst.prototypeIndex >= treeProtos.size())
                        continue;
                    const auto& proto = treeProtos[inst.prototypeIndex];
                    if (!proto.affectNavMesh)
                        continue;
                    if (asset->IsHoleAtUV(inst.normalizedXZ.x, inst.normalizedXZ.y))
                        continue;

                    glm::vec2 localXZ = asset->UVToLocalXZ(inst.normalizedXZ.x, inst.normalizedXZ.y);
                    float localY = asset->SampleNormalizedHeight(inst.normalizedXZ.x, inst.normalizedXZ.y) * maxH + inst.verticalOffset + proto.yOffset;
                    glm::vec3 treeBaseLocal(localXZ.x, localY, localXZ.y);

                    float r = std::max(0.1f, proto.colliderRadius * inst.Scale(proto));
                    float hh = std::max(0.2f, proto.colliderHalfHeight * inst.Scale(proto) * proto.yScale);
                    const auto basis = asset->GetTreeRotation(proto, inst);
                    glm::vec3 centerLocal = treeBaseLocal + basis * (proto.colliderOffset * inst.Scale(proto) * glm::vec3(1, proto.yScale, 1));
                    glm::vec3 halfExtents = glm::vec3(r) + glm::abs(basis[1]) * hh;

                    AppendBoxGeometry(worldMatrix, centerLocal, halfExtents, RC_NULL_AREA, worldVertices, worldIndices, triangleAreas);
                }
            }
        }
    }
}

NavigationSystem::NavigationSystem(Scene& scene)
    : m_Scene(scene)
{
}

void NavigationSystem::OnStart()
{
    auto surface = GetActiveSurface();
    if (surface && surface->autoBakeOnPlay && !surface->IsBaked())
        BakeSurface(m_Scene, *surface);
}

void NavigationSystem::OnStop()
{
    auto view = m_Scene.GetRegistry().view<NavMeshAgentComponent>();
    for (auto entity : view)
        view.get<NavMeshAgentComponent>(entity).ResetPath();
}

NavMeshSurfaceComponent* NavigationSystem::GetActiveSurface()
{
    auto view = m_Scene.GetRegistry().view<NavMeshSurfaceComponent>();
    for (auto entity : view)
    {
        if (!m_Scene.IsEntityActive(entity))
            continue;
        return &view.get<NavMeshSurfaceComponent>(entity);
    }
    return nullptr;
}

bool NavigationSystem::BakeSurface(Scene& scene, NavMeshSurfaceComponent& surface)
{
    surface.Clear();
    scene.GetTransformSystem().Update();

    std::vector<float> worldVertices;
    std::vector<int> worldIndices;
    std::vector<unsigned char> triangleAreas;
    CollectSceneNavGeometry(scene, worldVertices, worldIndices, triangleAreas);

    if (worldVertices.empty() || worldIndices.empty())
    {
        LOG_WARN("[NavMesh] No static mesh geometry found in scene to bake NavMesh.");
        return false;
    }

    dtNavMesh* navMesh = nullptr;
    if (!NavMeshBuilder::BuildSoloNavMesh(worldVertices, worldIndices, surface.config, navMesh, triangleAreas) || !navMesh)
    {
        LOG_ERROR("[NavMesh] Bake failed.");
        return false;
    }

    dtNavMeshQuery* navQuery = dtAllocNavMeshQuery();
    if (!navQuery || dtStatusFailed(navQuery->init(navMesh, 2048)))
    {
        LOG_ERROR("[NavMesh] Failed to initialize DetourNavMeshQuery.");
        if (navQuery)
            dtFreeNavMeshQuery(navQuery);
        NavMeshBuilder::FreeNavMesh(navMesh);
        return false;
    }

    surface.SetBakedData(navMesh, navQuery);
    return surface.IsBaked();
}

std::vector<glm::vec3> NavigationSystem::FindPathOnSurface(const NavMeshSurfaceComponent& surface, const glm::vec3& start, const glm::vec3& end)
{
    std::vector<glm::vec3> path;
    if (!surface.IsValid())
        return path;

    dtNavMeshQuery* query = surface.GetNavQuery();
    dtQueryFilter filter;
    filter.setIncludeFlags(0xffff);
    filter.setExcludeFlags(0);

    float extents[3] = { 2.0f, 4.0f, 2.0f };
    float spos[3] = { start.x, start.y, start.z };
    float epos[3] = { end.x, end.y, end.z };

    dtPolyRef startRef = 0;
    dtPolyRef endRef = 0;
    float nearestStart[3]{};
    float nearestEnd[3]{};

    query->findNearestPoly(spos, extents, &filter, &startRef, nearestStart);
    query->findNearestPoly(epos, extents, &filter, &endRef, nearestEnd);
    if (!startRef || !endRef)
        return path;

    constexpr int MAX_POLYS = 256;
    dtPolyRef polys[MAX_POLYS];
    int polyCount = 0;
    query->findPath(startRef, endRef, nearestStart, nearestEnd, &filter, polys, &polyCount, MAX_POLYS);

    if (polyCount > 0)
    {
        constexpr int MAX_STRAIGHT_PATH = 256;
        float straightPath[MAX_STRAIGHT_PATH * 3];
        unsigned char straightPathFlags[MAX_STRAIGHT_PATH];
        dtPolyRef straightPathPolys[MAX_STRAIGHT_PATH];
        int straightPathCount = 0;

        query->findStraightPath(
            nearestStart, nearestEnd, polys, polyCount,
            straightPath, straightPathFlags, straightPathPolys, &straightPathCount,
            MAX_STRAIGHT_PATH, 0);

        path.reserve(straightPathCount);
        for (int i = 0; i < straightPathCount; ++i)
            path.emplace_back(straightPath[i * 3], straightPath[i * 3 + 1], straightPath[i * 3 + 2]);
    }

    return path;
}

bool NavigationSystem::SamplePositionOnSurface(const NavMeshSurfaceComponent& surface, const glm::vec3& pos, glm::vec3& outPos, const glm::vec3& extents)
{
    if (!surface.IsValid())
        return false;

    dtQueryFilter filter;
    filter.setIncludeFlags(0xffff);
    filter.setExcludeFlags(0);

    float p[3] = { pos.x, pos.y, pos.z };
    float ext[3] = { extents.x, extents.y, extents.z };
    float nearest[3]{};
    dtPolyRef polyRef = 0;

    dtStatus status = surface.GetNavQuery()->findNearestPoly(p, ext, &filter, &polyRef, nearest);
    if (dtStatusSucceed(status) && polyRef != 0)
    {
        outPos = glm::vec3(nearest[0], nearest[1], nearest[2]);
        return true;
    }
    return false;
}

bool NavigationSystem::RaycastOnSurface(const NavMeshSurfaceComponent& surface, const glm::vec3& start, const glm::vec3& end, glm::vec3& outHit)
{
    if (!surface.IsValid())
        return false;

    dtNavMeshQuery* query = surface.GetNavQuery();
    dtQueryFilter filter;
    filter.setIncludeFlags(0xffff);
    filter.setExcludeFlags(0);

    float extents[3] = { 2.0f, 4.0f, 2.0f };
    float spos[3] = { start.x, start.y, start.z };
    float epos[3] = { end.x, end.y, end.z };

    dtPolyRef startRef = 0;
    float nearestStart[3]{};
    query->findNearestPoly(spos, extents, &filter, &startRef, nearestStart);
    if (!startRef)
        return false;

    float t = 0.0f;
    float hitNormal[3]{};
    constexpr int MAX_POLYS = 128;
    dtPolyRef polys[MAX_POLYS];
    int polyCount = 0;

    dtStatus status = query->raycast(startRef, spos, epos, &filter, &t, hitNormal, polys, &polyCount, MAX_POLYS);
    if (dtStatusSucceed(status) && t <= 1.0f)
    {
        outHit = start + (end - start) * t;
        return true;
    }
    return false;
}

std::vector<std::pair<glm::vec3, glm::vec3>> NavigationSystem::GetDebugLines(const NavMeshSurfaceComponent& surface)
{
    std::vector<std::pair<glm::vec3, glm::vec3>> lines;
    if (!surface.GetNavMesh() || !surface.IsBaked())
        return lines;

    const dtNavMesh* navMesh = surface.GetNavMesh();
    for (int i = 0; i < navMesh->getMaxTiles(); ++i)
    {
        const dtMeshTile* tile = navMesh->getTile(i);
        if (!tile || !tile->header)
            continue;

        for (int p = 0; p < tile->header->polyCount; ++p)
        {
            const dtPoly* poly = &tile->polys[p];
            if (poly->getType() == DT_POLYTYPE_OFFMESH_CONNECTION)
                continue;

            for (int v = 0; v < poly->vertCount; ++v)
            {
                int nextV = (v + 1) % poly->vertCount;
                const float* v0 = &tile->verts[poly->verts[v] * 3];
                const float* v1 = &tile->verts[poly->verts[nextV] * 3];
                lines.push_back({
                    glm::vec3(v0[0], v0[1] + 0.05f, v0[2]),
                    glm::vec3(v1[0], v1[1] + 0.05f, v1[2])
                });
            }
        }
    }
    return lines;
}

void NavigationSystem::DrawDebugSurface(const NavMeshSurfaceComponent& surface)
{
    if (!surface.GetNavMesh() || !surface.IsBaked())
        return;

    const glm::vec4 fillColor(surface.debugColor.r, surface.debugColor.g, surface.debugColor.b, surface.debugColor.a * 0.35f);
    const dtNavMesh* navMesh = surface.GetNavMesh();
    auto& renderer = DebugRenderer::Get();

    for (int i = 0; i < navMesh->getMaxTiles(); ++i)
    {
        const dtMeshTile* tile = navMesh->getTile(i);
        if (!tile || !tile->header)
            continue;

        for (int p = 0; p < tile->header->polyCount; ++p)
        {
            const dtPoly* poly = &tile->polys[p];
            if (poly->getType() == DT_POLYTYPE_OFFMESH_CONNECTION)
                continue;

            if (poly->vertCount >= 3)
            {
                const float* v0 = &tile->verts[poly->verts[0] * 3];
                const glm::vec3 p0(v0[0], v0[1] + 0.04f, v0[2]);
                for (int k = 1; k + 1 < poly->vertCount; ++k)
                {
                    const float* vk = &tile->verts[poly->verts[k] * 3];
                    const float* vk1 = &tile->verts[poly->verts[k + 1] * 3];
                    renderer.DrawSolidTriangle(
                        p0,
                        glm::vec3(vk[0], vk[1] + 0.04f, vk[2]),
                        glm::vec3(vk1[0], vk1[1] + 0.04f, vk1[2]),
                        fillColor
                    );
                }
            }

            for (int v = 0; v < poly->vertCount; ++v)
            {
                int nextV = (v + 1) % poly->vertCount;
                const float* v0 = &tile->verts[poly->verts[v] * 3];
                const float* v1 = &tile->verts[poly->verts[nextV] * 3];
                renderer.DrawLine(
                    glm::vec3(v0[0], v0[1] + 0.05f, v0[2]),
                    glm::vec3(v1[0], v1[1] + 0.05f, v1[2]),
                    surface.debugColor
                );
            }
        }
    }
}

std::vector<glm::vec3> NavigationSystem::FindPath(const glm::vec3& start, const glm::vec3& end)
{
    auto surface = GetActiveSurface();
    if (!surface || !surface->IsValid())
        return {};
    return FindPathOnSurface(*surface, start, end);
}

bool NavigationSystem::SamplePosition(const glm::vec3& pos, glm::vec3& outPos, const glm::vec3& extents)
{
    auto surface = GetActiveSurface();
    if (!surface || !surface->IsValid())
        return false;
    return SamplePositionOnSurface(*surface, pos, outPos, extents);
}

bool NavigationSystem::Raycast(const glm::vec3& start, const glm::vec3& end, glm::vec3& outHit)
{
    auto surface = GetActiveSurface();
    if (!surface || !surface->IsValid())
        return false;
    return RaycastOnSurface(*surface, start, end, outHit);
}

void NavigationSystem::Update(float dt)
{
    auto surface = GetActiveSurface();

    const bool isRuntime = (!Engine::Get() || !Engine::Get()->IsEditorMode());
    const bool debugEnabled = !isRuntime && DebugRenderer::Get().GetSettings().drawNavMesh;

    if (debugEnabled)
    {
        auto surfaceView = m_Scene.GetRegistry().view<NavMeshSurfaceComponent>();
        for (auto entity : surfaceView)
        {
            if (!m_Scene.IsEntityActive(entity))
                continue;

            const auto& s = surfaceView.get<NavMeshSurfaceComponent>(entity);
            if (!s.IsBaked())
                continue;

            DrawDebugSurface(s);
        }
    }

    if (!surface || !surface->IsValid())
        return;

    auto agentView = m_Scene.GetRegistry().view<TransformComponent, NavMeshAgentComponent>();
    for (auto entity : agentView)
    {
        if (!m_Scene.IsEntityActive(entity))
            continue;

        auto& transform = agentView.get<TransformComponent>(entity);
        auto& agent = agentView.get<NavMeshAgentComponent>(entity);

        glm::vec3 currentPos = transform.GetWorldPosition();

        if (agent.requestNewPath)
        {
            agent.requestNewPath = false;
            auto path = FindPathOnSurface(*surface, currentPos, agent.destination);
            if (path.size() >= 2)
            {
                agent.waypoints = std::move(path);
                agent.currentWaypointIndex = 1;
                agent.hasPath = true;
                agent.isMoving = true;
            }
            else
            {
                agent.hasPath = false;
                agent.isMoving = false;
                agent.velocity = glm::vec3(0.0f);
            }
        }

        if (debugEnabled && agent.drawDebugPath && agent.hasPath && !agent.waypoints.empty())
        {
            glm::vec3 p0 = currentPos + glm::vec3(0.0f, 0.2f, 0.0f);
            glm::vec3 p1 = agent.waypoints[agent.currentWaypointIndex] + glm::vec3(0.0f, 0.2f, 0.0f);
            DebugRenderer::Get().DrawLine(p0, p1, glm::vec4(1.0f, 0.9f, 0.1f, 1.0f));

            for (size_t i = agent.currentWaypointIndex; i + 1 < agent.waypoints.size(); ++i)
            {
                glm::vec3 from = agent.waypoints[i] + glm::vec3(0.0f, 0.2f, 0.0f);
                glm::vec3 to = agent.waypoints[i + 1] + glm::vec3(0.0f, 0.2f, 0.0f);
                DebugRenderer::Get().DrawLine(from, to, glm::vec4(0.2f, 0.8f, 1.0f, 1.0f));
            }
        }

        if (agent.isStopped || !agent.isMoving || !agent.hasPath)
            continue;

        if (agent.autoRepath)
        {
            agent.repathTimer += dt;
            if (agent.repathTimer >= agent.repathInterval)
            {
                agent.repathTimer = 0.0f;
                auto newPath = FindPathOnSurface(*surface, currentPos, agent.destination);
                if (newPath.size() >= 2)
                {
                    agent.waypoints = std::move(newPath);
                    agent.currentWaypointIndex = 1;
                }
            }
        }

        if (agent.currentWaypointIndex >= agent.waypoints.size())
        {
            agent.isMoving = false;
            agent.hasPath = false;
            agent.velocity = glm::vec3(0.0f);
            continue;
        }

        glm::vec3 targetWaypoint = agent.waypoints[agent.currentWaypointIndex];
        glm::vec3 toWaypoint = targetWaypoint - currentPos;
        float dist2D = glm::length(glm::vec2(toWaypoint.x, toWaypoint.z));

        constexpr float WAYPOINT_THRESHOLD = 0.35f;
        if (dist2D < WAYPOINT_THRESHOLD)
        {
            if (agent.currentWaypointIndex + 1 < agent.waypoints.size())
            {
                agent.currentWaypointIndex++;
                targetWaypoint = agent.waypoints[agent.currentWaypointIndex];
                toWaypoint = targetWaypoint - currentPos;
                dist2D = glm::length(glm::vec2(toWaypoint.x, toWaypoint.z));
            }
            else if (dist2D <= agent.stoppingDistance)
            {
                agent.isMoving = false;
                agent.hasPath = false;
                agent.velocity = glm::vec3(0.0f);
                continue;
            }
        }

        glm::vec3 moveDir = glm::vec3(toWaypoint.x, 0.0f, toWaypoint.z);
        float len = glm::length(moveDir);
        if (len > 0.001f)
        {
            moveDir /= len;
            glm::vec3 desiredVelocity = moveDir * agent.speed;
            float accelRate = std::clamp(agent.acceleration * dt, 0.0f, 1.0f);
            agent.velocity = glm::mix(agent.velocity, desiredVelocity, accelRate);
        }
        else
        {
            agent.velocity = glm::vec3(0.0f);
        }

        if (agent.updateRotation && len > 0.01f)
        {
            glm::quat currentRot = transform.GetRotation();
            glm::quat targetRot = glm::quatLookAt(-moveDir, glm::vec3(0.0f, 1.0f, 0.0f));
            float rotStep = std::clamp(glm::radians(agent.angularSpeed) * dt, 0.0f, 1.0f);
            transform.SetRotation(glm::slerp(currentRot, targetRot, rotStep));
        }

        if (agent.updatePosition)
        {
            if (m_Scene.HasComponent<CharacterBodyComponent>(entity))
            {
                auto& cb = m_Scene.GetComponent<CharacterBodyComponent>(entity);
                m_Scene.GetPhysicsSystem().GetPhysicsWorld().SetCharacterLinearVelocity(&cb, agent.velocity);
            }
            else if (m_Scene.HasComponent<RigidbodyComponent>(entity))
            {
                auto& rb = m_Scene.GetComponent<RigidbodyComponent>(entity);
                if (rb.bodyType == Physics::MotionType::KINEMATIC || rb.bodyType == Physics::MotionType::DYNAMIC)
                {
                    glm::vec3 currentVel = m_Scene.GetPhysicsSystem().GetPhysicsWorld().GetLinearVelocity(&rb);
                    m_Scene.GetPhysicsSystem().GetPhysicsWorld().SetLinearVelocity(&rb, glm::vec3(agent.velocity.x, currentVel.y, agent.velocity.z));
                }
                else
                {
                    transform.Translate(agent.velocity * dt);
                }
            }
            else
            {
                transform.Translate(agent.velocity * dt);
            }
        }
    }
}

}
