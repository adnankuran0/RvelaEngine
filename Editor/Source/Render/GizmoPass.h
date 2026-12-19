#pragma once
#include "Renderer/RenderPass.h"
#include "Renderer/Texture.h"
#include <glm/glm.hpp>
#include <unordered_set>

namespace rv {

class Scene;

enum class GizmoPriority : int
{
    None = 0,
    Decal = 1,
    Audio = 2,
    Particle = 3,
    Light = 4,
    Camera = 5
};

struct GizmoInfo
{
    uint32_t textureID = 0;
    GizmoPriority priority = GizmoPriority::None;
};

class GizmoPass : public RenderPass
{
public:
    static inline bool s_Enabled = true;

    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;

    GizmoInfo GetEntityPrimaryIcon(entt::registry& reg, entt::entity e);

    glm::mat4 CalculateBillboardTransform(const glm::vec3& worldPos, const glm::vec3& camPos, const glm::mat4& viewMat);

private:
    void DrawSelectionAABB(const RenderContext& ctx, RenderFrame& frame);
    void DrawNavMesh(const RenderContext& ctx, RenderFrame& frame);
    void DrawCameraFrustum(const RenderContext& ctx, RenderFrame& frame);
    void DrawDirectionalLightArrow(const RenderContext& ctx, RenderFrame& frame);
    void DrawSpotLightCone(const RenderContext& ctx, RenderFrame& frame);
    void DrawDecalGizmo(const RenderContext& ctx, RenderFrame& frame);
    void DrawReflectionProbeGizmo(const RenderContext& ctx, RenderFrame& frame);
    void DrawSkeleton(const RenderContext& ctx, RenderFrame& frame);


    void DrawEditorIconsVisual(const RenderContext& ctx, RenderFrame& frame);
    void DrawEditorIconsPicking(const RenderContext& ctx, RenderFrame& frame);

    const float m_GizmoScale = 0.05f;

    unsigned int m_QuadVAO;
    unsigned int m_QuadVBO;

    glm::mat4 m_CameraFrustumProj;
    const Scene* m_LastNavMeshScene = nullptr;
    std::unordered_set<uint32_t> m_AutoBakeAttempted;
};

}