#include "rvelapch.h"
#include "NavMeshSurfaceComponent.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshQuery.h"

namespace rv {

NavMeshSurfaceComponent::~NavMeshSurfaceComponent()
{
    Cleanup();
}

NavMeshSurfaceComponent::NavMeshSurfaceComponent(const NavMeshSurfaceComponent& other)
    : config(other.config)
    , autoBakeOnPlay(other.autoBakeOnPlay)
    , drawDebugMesh(other.drawDebugMesh)
    , debugColor(other.debugColor)
{
}

NavMeshSurfaceComponent& NavMeshSurfaceComponent::operator=(const NavMeshSurfaceComponent& other)
{
    if (this != &other)
    {
        Cleanup();
        config = other.config;
        autoBakeOnPlay = other.autoBakeOnPlay;
        drawDebugMesh = other.drawDebugMesh;
        debugColor = other.debugColor;
    }
    return *this;
}

NavMeshSurfaceComponent::NavMeshSurfaceComponent(NavMeshSurfaceComponent&& other) noexcept
    : config(other.config)
    , autoBakeOnPlay(other.autoBakeOnPlay)
    , drawDebugMesh(other.drawDebugMesh)
    , debugColor(other.debugColor)
    , m_NavMesh(other.m_NavMesh)
    , m_NavQuery(other.m_NavQuery)
    , m_IsBaked(other.m_IsBaked)
{
    other.m_NavMesh = nullptr;
    other.m_NavQuery = nullptr;
    other.m_IsBaked = false;
}

NavMeshSurfaceComponent& NavMeshSurfaceComponent::operator=(NavMeshSurfaceComponent&& other) noexcept
{
    if (this != &other)
    {
        Cleanup();
        config = other.config;
        autoBakeOnPlay = other.autoBakeOnPlay;
        drawDebugMesh = other.drawDebugMesh;
        debugColor = other.debugColor;
        m_NavMesh = other.m_NavMesh;
        m_NavQuery = other.m_NavQuery;
        m_IsBaked = other.m_IsBaked;

        other.m_NavMesh = nullptr;
        other.m_NavQuery = nullptr;
        other.m_IsBaked = false;
    }
    return *this;
}

void NavMeshSurfaceComponent::SetBakedData(dtNavMesh* navMesh, dtNavMeshQuery* navQuery)
{
    Cleanup();
    m_NavMesh = navMesh;
    m_NavQuery = navQuery;
    m_IsBaked = (m_NavMesh != nullptr && m_NavQuery != nullptr);
}

void NavMeshSurfaceComponent::Cleanup()
{
    if (m_NavQuery)
    {
        dtFreeNavMeshQuery(m_NavQuery);
        m_NavQuery = nullptr;
    }
    if (m_NavMesh)
    {
        NavMeshBuilder::FreeNavMesh(m_NavMesh);
        m_NavMesh = nullptr;
    }
    m_IsBaked = false;
}

void NavMeshSurfaceComponent::Clear()
{
    Cleanup();
}

nlohmann::json NavMeshSurfaceComponent::Serialize() const
{
    nlohmann::json j;
    j["cellSize"] = config.cellSize;
    j["cellHeight"] = config.cellHeight;
    j["agentHeight"] = config.agentHeight;
    j["agentRadius"] = config.agentRadius;
    j["agentMaxClimb"] = config.agentMaxClimb;
    j["agentMaxSlope"] = config.agentMaxSlope;
    j["regionMinSize"] = config.regionMinSize;
    j["regionMergeSize"] = config.regionMergeSize;
    j["edgeMaxLen"] = config.edgeMaxLen;
    j["edgeMaxError"] = config.edgeMaxError;
    j["vertsPerPoly"] = config.vertsPerPoly;
    j["detailSampleDist"] = config.detailSampleDist;
    j["detailSampleMaxError"] = config.detailSampleMaxError;
    j["filterLowHangingObstacles"] = config.filterLowHangingObstacles;

    j["autoBakeOnPlay"] = autoBakeOnPlay;
    j["drawDebugMesh"] = drawDebugMesh;
    j["debugColor"] = { debugColor.r, debugColor.g, debugColor.b, debugColor.a };
    return j;
}

void NavMeshSurfaceComponent::Deserialize(const nlohmann::json& j)
{
    config.cellSize = j.value("cellSize", 0.3f);
    config.cellHeight = j.value("cellHeight", 0.2f);
    config.agentHeight = j.value("agentHeight", 2.0f);
    config.agentRadius = j.value("agentRadius", 0.5f);
    config.agentMaxClimb = j.value("agentMaxClimb", 0.25f);
    config.agentMaxSlope = j.value("agentMaxSlope", 45.0f);
    config.regionMinSize = j.value("regionMinSize", 8.0f);
    config.regionMergeSize = j.value("regionMergeSize", 20.0f);
    config.edgeMaxLen = j.value("edgeMaxLen", 12.0f);
    config.edgeMaxError = j.value("edgeMaxError", 1.3f);
    config.vertsPerPoly = j.value("vertsPerPoly", 6.0f);
    config.detailSampleDist = j.value("detailSampleDist", 6.0f);
    config.detailSampleMaxError = j.value("detailSampleMaxError", 1.0f);
    config.filterLowHangingObstacles = j.value("filterLowHangingObstacles", false);

    autoBakeOnPlay = j.value("autoBakeOnPlay", true);
    drawDebugMesh = j.value("drawDebugMesh", true);

    if (j.contains("debugColor") && j["debugColor"].is_array() && j["debugColor"].size() == 4)
    {
        debugColor = glm::vec4(
            j["debugColor"][0].get<float>(),
            j["debugColor"][1].get<float>(),
            j["debugColor"][2].get<float>(),
            j["debugColor"][3].get<float>()
        );
    }
}

}
