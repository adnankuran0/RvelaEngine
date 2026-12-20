#include "editorpch.h"
#include "rvelapch.h"
#include "GizmoPass.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Camera.h"
#include "Renderer/DebugRenderer.h"
#include "Scene/Scene.h"
#include "Scene/Components.h"
#include "Renderer/ShaderManager.h"
#include "Render/IconLibrary.h"
#include "EditorSelection.h"
#include "Animation/AnimationSystem.h"
#include "Navigation/NavigationSystem.h"
#include "Scene/Components/NavMeshSurfaceComponent.h"
#include <unordered_set>

using namespace rv;

void GizmoPass::Init(const RenderContext& ctx, RenderFrame& frame)
{
    m_CameraFrustumProj = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 1.0f);

    static constexpr float quadVertices[] =
    {
       -1.0f,  1.0f, 0.0f,   0.0f, 0.0f,
       -1.0f, -1.0f, 0.0f,   0.0f, 1.0f,
        1.0f, -1.0f, 0.0f,   1.0f, 1.0f,

       -1.0f,  1.0f, 0.0f,   0.0f, 0.0f,
        1.0f, -1.0f, 0.0f,   1.0f, 1.0f,
        1.0f,  1.0f, 0.0f,   1.0f, 0.0f 
    };

    glGenVertexArrays(1, &m_QuadVAO);
    glGenBuffers(1, &m_QuadVBO);
    glBindVertexArray(m_QuadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_QuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
}

void GizmoPass::Execute(const RenderContext& ctx, RenderFrame& frame)
{
    if (ctx.scene->GetState() != SceneState::EDIT && ctx.scene->GetState() != SceneState::PAUSE)
        return;

    DrawSelectionAABB(ctx, frame);
    DrawNavMesh(ctx, frame);

    if (!s_Enabled)
        return;

    DrawCameraFrustum(ctx, frame);
    DrawDirectionalLightArrow(ctx, frame);
    DrawSpotLightCone(ctx, frame);
    DrawDecalGizmo(ctx, frame);
    DrawReflectionProbeGizmo(ctx, frame);
    DrawSkeleton(ctx, frame);

    DrawEditorIconsVisual(ctx, frame);
    DrawEditorIconsPicking(ctx, frame);
}

GizmoInfo GizmoPass::GetEntityPrimaryIcon(entt::registry& reg, entt::entity e)
{
    if (reg.all_of<CameraComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::Camera).GetID(), GizmoPriority::Camera};
    if (reg.all_of<ParticleEmitterComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::ParticleEmitter).GetID(), GizmoPriority::Particle };
    if (reg.all_of<DirectionalLightComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::DirectionalLight).GetID(), GizmoPriority::Light };
    if (reg.all_of<PointLightComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::PointLight).GetID(), GizmoPriority::Light };
    if (reg.all_of<SpotLightComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::SpotLight).GetID(), GizmoPriority::Light };
    if (reg.all_of<AudioEmitterComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::AudioEmitter).GetID(), GizmoPriority::Audio };
    if (reg.all_of<DecalComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::Texture).GetID(), GizmoPriority::Decal };
    if (reg.all_of<ReflectionProbeComponent>(e)) return { IconLibrary::Get().GetIcon(EditorIcon::Probe).GetID(), GizmoPriority::Light };

    return { 0, GizmoPriority::None };
}

glm::mat4 GizmoPass::CalculateBillboardTransform(const glm::vec3& worldPos, const glm::vec3& camPos, const glm::mat4& viewMat)
{
    float dist = glm::distance(worldPos, camPos);
    float scale = dist * m_GizmoScale;

    glm::mat4 model = glm::translate(glm::mat4(1.0f), worldPos);

    model[0][0] = viewMat[0][0]; model[0][1] = viewMat[1][0]; model[0][2] = viewMat[2][0];
    model[1][0] = viewMat[0][1]; model[1][1] = viewMat[1][1]; model[1][2] = viewMat[2][1];
    model[2][0] = viewMat[0][2]; model[2][1] = viewMat[1][2]; model[2][2] = viewMat[2][2];

    return glm::scale(model, glm::vec3(scale, scale, 1.0f));
}

void GizmoPass::DrawEditorIconsVisual(const RenderContext& ctx, RenderFrame& frame)
{
    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes) return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    GLenum drawBuffers[] = { GL_COLOR_ATTACHMENT0 };
    glDrawBuffers(1, drawBuffers);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    Shader& shader = ShaderManager::Get("Gizmo");
    shader.use();

    glm::mat4 view = ctx.camera->GetViewMatrix();
    glm::mat4 proj = ctx.camera->GetProjectionMatrix();
    shader.setMat4("u_ViewProj", proj * view);

    glBindVertexArray(m_QuadVAO);

    auto& reg = ctx.scene->GetRegistry();
    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();

    for (auto e : reg.view<TransformComponent>())
    {
        GizmoInfo icon = GetEntityPrimaryIcon(reg, e);
        if (icon.priority == GizmoPriority::None) continue;

        auto& tc = reg.get<TransformComponent>(e);
        glm::mat4 model = CalculateBillboardTransform(tc.GetWorldPosition(), ctx.camera->Position, view);

        shader.setMat4("u_Model", model);

        if (e == selectedEntity)
            shader.setVec4("u_TintColor", glm::vec4(1.0f, 0.7f, 0.3f, 1.0f));
        else if (EditorSelection::Get().IsSelected(e))
            shader.setVec4("u_TintColor", glm::vec4(0.85f, 0.6f, 0.25f, 1.0f));
        else
            shader.setVec4("u_TintColor", glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));

        glBindTextureUnit(0, icon.textureID);
        shader.setInt("u_IconTexture", 0);

        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glDisable(GL_BLEND);

    glBindTextureUnit(0, 0);

    glDepthMask(GL_TRUE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
void GizmoPass::DrawEditorIconsPicking(const RenderContext& ctx, RenderFrame& frame)
{
    auto* entityBufferRes = frame.registry.Get(RenderTargetID::EntityBuffer);
    if (entityBufferRes) {
        GLenum pickBuffer = GL_COLOR_ATTACHMENT3;
        glNamedFramebufferDrawBuffers(entityBufferRes->id, 1, &pickBuffer);
    }
    if (!entityBufferRes) return;

    glBindFramebuffer(GL_FRAMEBUFFER, entityBufferRes->id);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    glDisable(GL_BLEND);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    Shader& shader = ShaderManager::Get("EntityBuffer");
    shader.use();

    glBindVertexArray(m_QuadVAO);
    auto& reg = ctx.scene->GetRegistry();

    glm::mat4 view = ctx.camera->GetViewMatrix();

    for (auto e : reg.view<TransformComponent>())
    {
        GizmoInfo icon = GetEntityPrimaryIcon(reg, e);
        if (icon.priority == GizmoPriority::None) continue;

        auto& tc = reg.get<TransformComponent>(e);

        glm::mat4 model = CalculateBillboardTransform(tc.GetWorldPosition(), ctx.camera->Position, view);

        shader.setMat4("model", model);
        shader.setUInt("u_EntityID", static_cast<uint32_t>(e));

        shader.setInt("billboardMode", 0);

        shader.setInt("transparencyMode", 0);

        shader.setBool("useAlbedoMap", true);
        shader.setVec4("albedoColor", glm::vec4(1.0f));
        shader.setVec2("UVScale", glm::vec2(1.0f));
        shader.setVec2("UVOffset", glm::vec2(0.0f));

        glBindTextureUnit(0, icon.textureID);
        shader.setInt("albedoMap", 0);

        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glBindTextureUnit(0, 0);
    glBindVertexArray(0);

    GLenum allBuffers[4] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3 };
    glNamedFramebufferDrawBuffers(entityBufferRes->id, 4, allBuffers);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
void GizmoPass::DrawCameraFrustum(const RenderContext& ctx, RenderFrame& frame)
{
    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes) return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    DebugRenderer::Get().BeginFrame();

    auto& registry = ctx.scene->GetRegistry();
    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();

    for (auto e : registry.view<TransformComponent, CameraComponent>())
    {
        bool isSelected = (e == selectedEntity || EditorSelection::Get().IsSelected(e));
        auto& tc = registry.get<TransformComponent>(e);

        glm::mat4 targetCameraView = glm::inverse(tc.GetWorldMatrix());
        glm::mat4 invTargetViewProj = glm::inverse(m_CameraFrustumProj * targetCameraView);

        glm::vec4 frustumColor = isSelected
            ? glm::vec4(1.0f, 0.55f, 0.1f, 1.0f)
            : glm::vec4(0.7f, 0.7f, 0.7f, 0.4f);

        DebugRenderer::Get().DrawFrustum(invTargetViewProj, frustumColor);
    }

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
    DebugRenderer::Get().EndFrame(editorViewProj);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GizmoPass::DrawDirectionalLightArrow(const RenderContext& ctx, RenderFrame& frame)
{
    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes) return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    DebugRenderer::Get().BeginFrame();

    auto& registry = ctx.scene->GetRegistry();
    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();

    for (auto e : registry.view<TransformComponent, DirectionalLightComponent>())
    {
        bool isSelected = (e == selectedEntity || EditorSelection::Get().IsSelected(e));
        auto& tc = registry.get<TransformComponent>(e);
        auto& dirLight = registry.get<DirectionalLightComponent>(e);

        glm::mat4 worldMat = tc.GetWorldMatrix();
        glm::vec3 pos = tc.GetWorldPosition();

        glm::vec3 forward = -glm::normalize(glm::vec3(worldMat[2]));
        glm::vec3 right = glm::normalize(glm::vec3(worldMat[0]));
        glm::vec3 up = glm::normalize(glm::vec3(worldMat[1]));

        float arrowLength = 1.5f;
        float headLength = 0.45f;
        float headRadius = 0.22f;

        glm::vec3 endPos = pos + (forward * arrowLength);
        glm::vec3 basePos = endPos - (forward * headLength);

        glm::vec4 arrowColor = isSelected
            ? glm::vec4(1.0f, 0.55f, 0.1f, 1.0f)
            : glm::vec4(dirLight.color * 0.75f, 0.45f);

        DebugRenderer::Get().DrawLine(pos, endPos, arrowColor);

        glm::vec3 pRight = basePos + (right * headRadius);
        glm::vec3 pLeft = basePos - (right * headRadius);
        glm::vec3 pUp = basePos + (up * headRadius);
        glm::vec3 pDown = basePos - (up * headRadius);

        DebugRenderer::Get().DrawLine(endPos, pRight, arrowColor);
        DebugRenderer::Get().DrawLine(endPos, pLeft, arrowColor);
        DebugRenderer::Get().DrawLine(endPos, pUp, arrowColor);
        DebugRenderer::Get().DrawLine(endPos, pDown, arrowColor);

        DebugRenderer::Get().DrawLine(pRight, pUp, arrowColor);
        DebugRenderer::Get().DrawLine(pUp, pLeft, arrowColor);
        DebugRenderer::Get().DrawLine(pLeft, pDown, arrowColor);
        DebugRenderer::Get().DrawLine(pDown, pRight, arrowColor);
    }

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
    DebugRenderer::Get().EndFrame(editorViewProj);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GizmoPass::DrawSpotLightCone(const RenderContext& ctx, RenderFrame& frame)
{
    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes) return;

    auto& registry = ctx.scene->GetRegistry();
    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();

    bool hasSpotToDraw = false;
    for (auto e : registry.view<TransformComponent, SpotLightComponent>())
    {
        hasSpotToDraw = true;
        break;
    }
    if (!hasSpotToDraw) return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    DebugRenderer::Get().BeginFrame();

    for (auto e : registry.view<TransformComponent, SpotLightComponent>())
    {
        bool isSelected = (e == selectedEntity || EditorSelection::Get().IsSelected(e));

        auto& tc = registry.get<TransformComponent>(e);
        auto& sl = registry.get<SpotLightComponent>(e);

        glm::vec3 pos = tc.GetWorldPosition();
        glm::vec3 forward = tc.GetForward();
        glm::vec3 up = tc.GetUp();
        glm::vec3 right = tc.GetRight();

        float length = std::max(0.5f, sl.radius);
        float outerAngleRad = glm::radians(std::min(89.0f, std::max(1.0f, sl.outerAngle)));
        float outerRadius = length * std::tan(outerAngleRad);

        glm::vec3 endCenter = pos + forward * length;

        glm::vec4 color = isSelected
            ? glm::vec4(1.0f, 0.55f, 0.1f, 1.0f)
            : glm::vec4(sl.color * 0.8f, 0.5f);

        DebugRenderer::Get().DrawLine(pos, endCenter, color * 0.7f);

        constexpr int segments = 16;
        glm::vec3 prevPoint(0.0f);
        glm::vec3 firstPoint(0.0f);

        for (int i = 0; i <= segments; ++i)
        {
            float angle = (static_cast<float>(i) / static_cast<float>(segments)) * glm::two_pi<float>();
            glm::vec3 offset = (right * std::cos(angle) + up * std::sin(angle)) * outerRadius;
            glm::vec3 currentPoint = endCenter + offset;

            if (i == 0)
            {
                firstPoint = currentPoint;
            }
            else
            {
                DebugRenderer::Get().DrawLine(prevPoint, currentPoint, color);
            }

            if (i % (segments / 4) == 0 && i < segments)
            {
                DebugRenderer::Get().DrawLine(pos, currentPoint, color);
            }

            prevPoint = currentPoint;
        }

        if (isSelected && sl.innerAngle < sl.outerAngle)
        {
            float innerAngleRad = glm::radians(std::min(89.0f, std::max(1.0f, sl.innerAngle)));
            float innerRadius = length * std::tan(innerAngleRad);
            glm::vec4 innerColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.4f);

            glm::vec3 prevInnerPoint(0.0f);
            for (int i = 0; i <= segments; ++i)
            {
                float angle = (static_cast<float>(i) / static_cast<float>(segments)) * glm::two_pi<float>();
                glm::vec3 offset = (right * std::cos(angle) + up * std::sin(angle)) * innerRadius;
                glm::vec3 currentPoint = endCenter + offset;

                if (i > 0)
                {
                    DebugRenderer::Get().DrawLine(prevInnerPoint, currentPoint, innerColor);
                }
                prevInnerPoint = currentPoint;
            }
        }
    }

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
    DebugRenderer::Get().EndFrame(editorViewProj);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GizmoPass::DrawDecalGizmo(const RenderContext& ctx, RenderFrame& frame)
{
    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes) return;

    auto& registry = ctx.scene->GetRegistry();
    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();

    bool hasDecalToDraw = false;
    for (auto e : registry.view<TransformComponent, DecalComponent>())
    {
        if (e == selectedEntity || EditorSelection::Get().IsSelected(e))
        {
            hasDecalToDraw = true;
            break;
        }
    }
    if (!hasDecalToDraw) return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    DebugRenderer::Get().BeginFrame();

    const glm::vec4 boxColor = glm::vec4(0.2f, 0.8f, 1.0f, 0.9f);
    const glm::vec4 arrowColor = glm::vec4(1.0f, 0.5f, 0.1f, 1.0f);

    for (auto e : registry.view<TransformComponent, DecalComponent>())
    {
        if (e != selectedEntity && !EditorSelection::Get().IsSelected(e))
            continue;

        auto& tc = registry.get<TransformComponent>(e);
        glm::mat4 worldMat = tc.GetWorldMatrix();

        glm::vec3 c[8] = {
            glm::vec3(worldMat * glm::vec4(-0.5f, -0.5f, -0.5f, 1.0f)),
            glm::vec3(worldMat * glm::vec4( 0.5f, -0.5f, -0.5f, 1.0f)),
            glm::vec3(worldMat * glm::vec4( 0.5f,  0.5f, -0.5f, 1.0f)),
            glm::vec3(worldMat * glm::vec4(-0.5f,  0.5f, -0.5f, 1.0f)),
            glm::vec3(worldMat * glm::vec4(-0.5f, -0.5f,  0.5f, 1.0f)),
            glm::vec3(worldMat * glm::vec4( 0.5f, -0.5f,  0.5f, 1.0f)),
            glm::vec3(worldMat * glm::vec4( 0.5f,  0.5f,  0.5f, 1.0f)),
            glm::vec3(worldMat * glm::vec4(-0.5f,  0.5f,  0.5f, 1.0f))
        };

        // Back
        DebugRenderer::Get().DrawLine(c[0], c[1], boxColor);
        DebugRenderer::Get().DrawLine(c[1], c[2], boxColor);
        DebugRenderer::Get().DrawLine(c[2], c[3], boxColor);
        DebugRenderer::Get().DrawLine(c[3], c[0], boxColor);

        // Front
        DebugRenderer::Get().DrawLine(c[4], c[5], boxColor);
        DebugRenderer::Get().DrawLine(c[5], c[6], boxColor);
        DebugRenderer::Get().DrawLine(c[6], c[7], boxColor);
        DebugRenderer::Get().DrawLine(c[7], c[4], boxColor);

        // Edges
        DebugRenderer::Get().DrawLine(c[0], c[4], boxColor);
        DebugRenderer::Get().DrawLine(c[1], c[5], boxColor);
        DebugRenderer::Get().DrawLine(c[2], c[6], boxColor);
        DebugRenderer::Get().DrawLine(c[3], c[7], boxColor);

        glm::vec3 center = tc.GetWorldPosition();
        glm::vec3 forward = tc.GetForward();
        glm::vec3 up = tc.GetUp();
        glm::vec3 right = tc.GetRight();
        glm::vec3 halfScale = tc.GetWorldScale() * 0.5f;
        float arrowLen = halfScale.z > 0.001f ? halfScale.z : 0.5f;

        glm::vec3 arrowStart = center;
        glm::vec3 arrowEnd = center + forward * arrowLen;
        DebugRenderer::Get().DrawLine(arrowStart, arrowEnd, arrowColor);

        float headLen = arrowLen * 0.25f;
        float headRad = headLen * 0.5f;
        glm::vec3 base = arrowEnd - forward * headLen;
        DebugRenderer::Get().DrawLine(arrowEnd, base + right * headRad, arrowColor);
        DebugRenderer::Get().DrawLine(arrowEnd, base - right * headRad, arrowColor);
        DebugRenderer::Get().DrawLine(arrowEnd, base + up * headRad, arrowColor);
        DebugRenderer::Get().DrawLine(arrowEnd, base - up * headRad, arrowColor);
    }

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
    DebugRenderer::Get().EndFrame(editorViewProj);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GizmoPass::DrawReflectionProbeGizmo(const RenderContext& ctx, RenderFrame& frame)
{
    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes) return;

    auto& registry = ctx.scene->GetRegistry();
    auto probeView = registry.view<TransformComponent, ReflectionProbeComponent>();
    if (probeView.begin() == probeView.end()) return;

    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    DebugRenderer::Get().BeginFrame();

    for (auto e : probeView)
    {
        if (ctx.scene && !ctx.scene->IsEntityActive(e))
            continue;

        bool isSelected = (e == selectedEntity || EditorSelection::Get().IsSelected(e));

        auto& tc = registry.get<TransformComponent>(e);
        auto& probe = registry.get<ReflectionProbeComponent>(e);

        const glm::vec4 outerBoxColor = isSelected
            ? glm::vec4(1.0f, 0.85f, 0.15f, 1.0f)
            : glm::vec4(0.85f, 0.8f, 0.35f, 0.45f);

        glm::vec3 center = tc.GetWorldPosition();
        glm::vec3 extents = probe.extents * tc.GetWorldScale();

        DebugRenderer::Get().DrawBox(center - extents, center + extents, outerBoxColor);

        if (isSelected)
        {
            if (probe.blendDistance > 0.001f)
            {
                glm::vec3 innerExtents = glm::max(extents - glm::vec3(probe.blendDistance), glm::vec3(0.01f));
                const glm::vec4 innerColor = glm::vec4(0.3f, 0.85f, 1.0f, 0.65f);
                DebugRenderer::Get().DrawBox(center - innerExtents, center + innerExtents, innerColor);
            }

            if (glm::length(probe.originOffset) > 0.001f)
            {
                glm::vec3 worldCapturePos = center + probe.originOffset;
                const glm::vec4 originColor = glm::vec4(1.0f, 0.4f, 0.1f, 1.0f);
                DebugRenderer::Get().DrawLine(center, worldCapturePos, originColor);
                DebugRenderer::Get().DrawBox(worldCapturePos - glm::vec3(0.08f), worldCapturePos + glm::vec3(0.08f), originColor);
            }
        }
    }

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
    DebugRenderer::Get().EndFrame(editorViewProj);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GizmoPass::DrawSelectionAABB(const RenderContext& ctx, RenderFrame& frame)
{
    const auto& selected = EditorSelection::Get().GetSelectedEntities();
    if (selected.empty() || !ctx.camera || !ctx.scene)
        return;

    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes)
        return;

    auto& reg = ctx.scene->GetRegistry();

    bool isMultiSelection = (selected.size() > 1);
    bool isCompoundSelection = false;

    if (selected.size() == 1)
    {
        entt::entity single = selected[0];
        if (reg.valid(single))
        {
            if (reg.all_of<SceneTreeComponent>(single))
            {
                const auto& stc = reg.get<SceneTreeComponent>(single);
                if (!stc.children.empty())
                {
                    isCompoundSelection = true;
                }
            }
            if (reg.all_of<PrefabComponent>(single))
            {
                isCompoundSelection = true;
            }
        }
    }

    if (!isMultiSelection && !isCompoundSelection)
        return;

    AABB collectiveAABB;
    std::unordered_set<entt::entity> visited;
    int boundsFound = 0;

    auto CollectBoundsRecursive = [&](auto self, entt::entity e) -> void {
        if (e == entt::null || !reg.valid(e))
            return;
        if (!visited.insert(e).second)
            return;

        if (reg.all_of<MeshRendererComponent>(e))
        {
            const auto& mr = reg.get<MeshRendererComponent>(e);
            AABB aabb = mr.worldAABB;
            if (!aabb.IsValid() && mr.localAABB.IsValid() && reg.all_of<TransformComponent>(e))
            {
                aabb = mr.localAABB.CalculateWorldAABB(reg.get<TransformComponent>(e).GetWorldMatrix());
            }

            if (aabb.IsValid())
            {
                collectiveAABB.Expand(aabb.min);
                collectiveAABB.Expand(aabb.max);
                boundsFound++;
            }
        }

        if (reg.all_of<SkeletalMeshRendererComponent>(e))
        {
            const auto& smr = reg.get<SkeletalMeshRendererComponent>(e);
            AABB aabb = smr.worldAABB;
            if (!aabb.IsValid() && smr.localAABB.IsValid() && reg.all_of<TransformComponent>(e))
            {
                aabb = smr.localAABB.CalculateWorldAABB(reg.get<TransformComponent>(e).GetWorldMatrix());
            }

            if (aabb.IsValid())
            {
                collectiveAABB.Expand(aabb.min);
                collectiveAABB.Expand(aabb.max);
                boundsFound++;
            }
        }

        if (reg.all_of<DecalComponent>(e))
        {
            const auto& dec = reg.get<DecalComponent>(e);
            AABB aabb = dec.worldAABB;
            if (!aabb.IsValid() && dec.localAABB.IsValid() && reg.all_of<TransformComponent>(e))
            {
                aabb = dec.localAABB.CalculateWorldAABB(reg.get<TransformComponent>(e).GetWorldMatrix());
            }

            if (aabb.IsValid())
            {
                collectiveAABB.Expand(aabb.min);
                collectiveAABB.Expand(aabb.max);
                boundsFound++;
            }
        }

        if (reg.all_of<SceneTreeComponent>(e))
        {
            const auto& stc = reg.get<SceneTreeComponent>(e);
            for (auto child : stc.children)
            {
                self(self, child);
            }
        }
    };

    for (auto e : selected)
    {
        CollectBoundsRecursive(CollectBoundsRecursive, e);
    }

    if (boundsFound == 0)
    {
        for (auto e : selected)
        {
            if (reg.valid(e) && reg.all_of<TransformComponent>(e))
            {
                glm::vec3 pos = reg.get<TransformComponent>(e).GetWorldPosition();
                collectiveAABB.Expand(pos - glm::vec3(0.3f));
                collectiveAABB.Expand(pos + glm::vec3(0.3f));
                boundsFound++;
            }
        }
    }

    if (!collectiveAABB.IsValid())
        return;

    if (selected.size() == 1 && boundsFound <= 1)
        return;

    glm::vec3 bMin = collectiveAABB.min;
    glm::vec3 bMax = collectiveAABB.max;

    constexpr float minSize = 0.05f;
    if (bMax.x - bMin.x < minSize) { bMin.x -= minSize * 0.5f; bMax.x += minSize * 0.5f; }
    if (bMax.y - bMin.y < minSize) { bMin.y -= minSize * 0.5f; bMax.y += minSize * 0.5f; }
    if (bMax.z - bMin.z < minSize) { bMin.z -= minSize * 0.5f; bMax.z += minSize * 0.5f; }

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    auto DrawAABBLines = [&](const glm::vec4& edgeColor) {
        DebugRenderer::Get().DrawBox(bMin, bMax, edgeColor);
    };

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    DebugRenderer::Get().BeginFrame();
    DrawAABBLines(glm::vec4(1.0f, 0.65f, 0.10f, 0.22f));
    DebugRenderer::Get().EndFrame(editorViewProj);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);

    DebugRenderer::Get().BeginFrame();
    DrawAABBLines(glm::vec4(1.0f, 0.68f, 0.12f, 0.95f));
    DebugRenderer::Get().EndFrame(editorViewProj);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

namespace {

void DrawWireCircle(const glm::vec3& center, const glm::vec3& axisU, const glm::vec3& axisV, float radius, const glm::vec4& color, int segments = 20)
{
    constexpr float twoPi = 6.28318530718f;
    glm::vec3 prev = center + axisU * radius;
    for (int i = 1; i <= segments; ++i)
    {
        float a = (static_cast<float>(i) / static_cast<float>(segments)) * twoPi;
        glm::vec3 next = center + (axisU * std::cos(a) + axisV * std::sin(a)) * radius;
        DebugRenderer::Get().DrawLine(prev, next, color);
        prev = next;
    }
}

void DrawWireSphere(const glm::vec3& center, float radius, const glm::vec4& color)
{
    if (radius <= 1e-5f)
        return;
    DrawWireCircle(center, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), radius, color);
    DrawWireCircle(center, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), radius, color);
    DrawWireCircle(center, glm::vec3(0, 1, 0), glm::vec3(0, 0, 1), radius, color);
}

void DrawWireCapsule(const glm::vec3& p0, const glm::vec3& p1, float radius, const glm::vec4& color)
{
    if (radius <= 1e-5f)
        return;

    glm::vec3 dir = p1 - p0;
    float len = glm::length(dir);
    if (len < 1e-5f)
    {
        DrawWireSphere(p0, radius, color);
        return;
    }

    glm::vec3 up = dir / len;
    glm::vec3 ref = (std::abs(up.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 right = glm::normalize(glm::cross(ref, up));
    glm::vec3 forward = glm::normalize(glm::cross(up, right));

    DrawWireCircle(p0, right, forward, radius, color);
    DrawWireCircle(p1, right, forward, radius, color);

    DebugRenderer::Get().DrawLine(p0 + right * radius, p1 + right * radius, color);
    DebugRenderer::Get().DrawLine(p0 - right * radius, p1 - right * radius, color);
    DebugRenderer::Get().DrawLine(p0 + forward * radius, p1 + forward * radius, color);
    DebugRenderer::Get().DrawLine(p0 - forward * radius, p1 - forward * radius, color);

    constexpr int halfSegs = 10;
    constexpr float pi = 3.14159265359f;
    auto drawHalfArc = [&](const glm::vec3& c, const glm::vec3& u, const glm::vec3& v) {
        glm::vec3 prev = c + u * radius;
        for (int i = 1; i <= halfSegs; ++i)
        {
            float a = (static_cast<float>(i) / static_cast<float>(halfSegs)) * pi;
            glm::vec3 next = c + (u * std::cos(a) + v * std::sin(a)) * radius;
            DebugRenderer::Get().DrawLine(prev, next, color);
            prev = next;
        }
    };
    drawHalfArc(p0, right, -up);
    drawHalfArc(p0, forward, -up);
    drawHalfArc(p1, right, up);
    drawHalfArc(p1, forward, up);
}

}

void GizmoPass::DrawSkeleton(const RenderContext& ctx, RenderFrame& frame)
{
    if (!DebugRenderer::Get().GetSettings().drawSkeleton)
        return;

    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();
    if (selectedEntity == entt::null || !ctx.scene)
        return;

    auto& reg = ctx.scene->GetRegistry();
    if (!reg.valid(selectedEntity) || !reg.all_of<SkeletonComponent, TransformComponent>(selectedEntity))
        return;

    auto& skel = reg.get<SkeletonComponent>(selectedEntity);
    auto skelAsset = skel.GetSkeleton();
    if (!skelAsset || !skelAsset->IsValid())
        return;

    const auto& springBones = skelAsset->GetSpringBoneProfile();

    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes)
        return;

    uint32_t boneCount = skelAsset->GetBoneCount();
    if (skel.modelSpaceMatrices.size() != boneCount)
        AnimationSystem::UpdateSkeletonBones(skel);
    if (skel.modelSpaceMatrices.size() != boneCount)
        return;

    const glm::mat4 entityWorldMat = reg.get<TransformComponent>(selectedEntity).GetWorldMatrix();
    float entityScale = std::max({
        glm::length(glm::vec3(entityWorldMat[0])),
        glm::length(glm::vec3(entityWorldMat[1])),
        glm::length(glm::vec3(entityWorldMat[2])),
        1e-4f
    });

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    DebugRenderer::Get().BeginFrame();

    const glm::vec4 boneLineColor(0.85f, 0.85f, 0.9f, 0.8f);
    const glm::vec4 jointColor(1.0f, 0.75f, 0.2f, 0.9f);
    const float jointSize = 0.008f * entityScale;
    for (uint32_t i = 0; i < boneCount; ++i)
    {
        glm::vec3 joint = glm::vec3((entityWorldMat * skel.modelSpaceMatrices[i])[3]);

        int32_t parentIdx = skelAsset->GetParentIndex(i);
        if (parentIdx >= 0 && static_cast<uint32_t>(parentIdx) < boneCount)
        {
            glm::vec3 parentJoint = glm::vec3((entityWorldMat * skel.modelSpaceMatrices[parentIdx])[3]);
            DebugRenderer::Get().DrawLine(parentJoint, joint, boneLineColor);
        }

        DebugRenderer::Get().DrawLine(joint - glm::vec3(jointSize, 0, 0), joint + glm::vec3(jointSize, 0, 0), jointColor);
        DebugRenderer::Get().DrawLine(joint - glm::vec3(0, jointSize, 0), joint + glm::vec3(0, jointSize, 0), jointColor);
        DebugRenderer::Get().DrawLine(joint - glm::vec3(0, 0, jointSize), joint + glm::vec3(0, 0, jointSize), jointColor);
    }

    const glm::vec4 colliderColor(0.15f, 0.95f, 0.85f, 0.9f);
    for (const auto& col : springBones.colliders)
    {
        if (!col.enabled || col.radius <= 0.0f)
            continue;

        glm::mat4 colMat = entityWorldMat;
        if (!col.boneName.empty())
        {
            int32_t bIdx = skelAsset->FindBoneIndex(col.boneName);
            if (bIdx >= 0 && static_cast<uint32_t>(bIdx) < boneCount)
                colMat = entityWorldMat * skel.modelSpaceMatrices[bIdx];
        }

        float colScale = std::max({
            glm::length(glm::vec3(colMat[0])),
            glm::length(glm::vec3(colMat[1])),
            glm::length(glm::vec3(colMat[2])),
            1e-4f
        });

        glm::vec3 p0 = glm::vec3(colMat * glm::vec4(col.offset, 1.0f));
        if (col.type == SpringColliderType::Sphere)
        {
            DrawWireSphere(p0, col.radius * colScale, colliderColor);
        }
        else
        {
            glm::vec3 p1 = glm::vec3(colMat * glm::vec4(col.endOffset, 1.0f));
            DrawWireCapsule(p0, p1, col.radius * colScale, colliderColor);
        }
    }

    if (springBones.enabled)
    {
        std::vector<int32_t> firstChild(boneCount, -1);
        for (uint32_t i = 0; i < boneCount; ++i)
        {
            int32_t p = skelAsset->GetParentIndex(i);
            if (p >= 0 && static_cast<uint32_t>(p) < boneCount && firstChild[p] < 0)
                firstChild[p] = static_cast<int32_t>(i);
        }

        const glm::vec4 boneColor(1.0f, 0.35f, 0.85f, 0.95f);
        for (const auto& grp : springBones.groups)
        {
            if (!grp.enabled || grp.bonePattern.empty())
                continue;

            std::vector<uint8_t> visited(boneCount, 0);
            for (uint32_t i = 0; i < boneCount; ++i)
            {
                if (SpringBoneGroup::MatchBonePattern(grp.bonePattern, skelAsset->GetBoneName(i)))
                    visited[i] = 1;
                else if (grp.includeChildren)
                {
                    int32_t p = skelAsset->GetParentIndex(i);
                    if (p >= 0 && visited[p])
                        visited[i] = 1;
                }
            }

            for (uint32_t i = 0; i < boneCount; ++i)
            {
                if (!visited[i])
                    continue;

                glm::vec3 localTip(0.0f, std::max(grp.tipLength, 0.01f), 0.0f);
                if (firstChild[i] >= 0)
                {
                    glm::vec3 childPos = skelAsset->GetBindPosition(static_cast<uint32_t>(firstChild[i]));
                    if (glm::length(childPos) > 1e-4f)
                        localTip = childPos;
                }

                glm::mat4 boneWorldMat = entityWorldMat * skel.modelSpaceMatrices[i];
                glm::vec3 origin = glm::vec3(boneWorldMat[3]);
                glm::vec3 tip = glm::vec3(boneWorldMat * glm::vec4(localTip, 1.0f));

                DebugRenderer::Get().DrawLine(origin, tip, boneColor);
                DrawWireSphere(tip, grp.collisionRadius * entityScale, boneColor);
            }
        }
    }

    if (auto* ikComp = reg.try_get<IKComponent>(selectedEntity))
    {
        if (ikComp->enabled)
        {
            const float markerRadius = 0.035f * entityScale;
            const glm::vec4 rayHitColor(0.2f, 0.95f, 0.35f, 0.95f);
            const glm::vec4 rayMissColor(0.95f, 0.25f, 0.25f, 0.85f);
            const glm::vec4 normalColor(0.2f, 0.9f, 1.0f, 0.95f);
            const glm::vec4 targetColor(1.0f, 0.9f, 0.15f, 0.95f);
            const glm::vec4 poleColor(1.0f, 0.5f, 0.15f, 0.9f);
            const glm::vec4 lookAtColor(0.95f, 0.3f, 0.95f, 0.95f);

            auto drawFootDebug = [&](const IKFootDebugInfo& dbg)
            {
                if (!dbg.valid)
                    return;
                DebugRenderer::Get().DrawLine(dbg.rayOrigin, dbg.hit ? dbg.hitPoint : dbg.rayEnd, dbg.hit ? rayHitColor : rayMissColor);
                if (dbg.hit)
                {
                    DebugRenderer::Get().DrawLine(dbg.hitPoint, dbg.hitPoint + dbg.hitNormal * (0.25f * entityScale), normalColor);
                    DrawWireSphere(dbg.targetPos, markerRadius, targetColor);
                }
                DrawWireSphere(dbg.polePos, markerRadius * 0.7f, poleColor);
            };

            drawFootDebug(ikComp->runtime.leftFootDebug);
            drawFootDebug(ikComp->runtime.rightFootDebug);

            for (const auto& chain : ikComp->twoBoneChains)
            {
                if (!chain.enabled)
                    continue;
                DrawWireSphere(chain.targetPosition, markerRadius, targetColor);
                if (chain.usePoleVector)
                    DrawWireSphere(chain.polePosition, markerRadius * 0.7f, poleColor);
            }

            if (ikComp->lookAt.enabled)
                DrawWireSphere(ikComp->lookAt.targetPosition, markerRadius, lookAtColor);
        }
    }

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
    DebugRenderer::Get().EndFrame(editorViewProj);

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GizmoPass::DrawNavMesh(const RenderContext& ctx, RenderFrame& frame)
{
    if (!DebugRenderer::Get().GetSettings().drawNavMesh)
    {
        m_AutoBakeAttempted.clear();
        return;
    }

    if (!ctx.scene || !ctx.camera)
        return;

    if (m_LastNavMeshScene != ctx.scene)
    {
        m_LastNavMeshScene = ctx.scene;
        m_AutoBakeAttempted.clear();
    }

    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);
    auto* depthTexRes = frame.registry.Get(RenderTargetID::DepthTexture);
    if (!finalFboRes || !depthTexRes)
        return;

    bool hasLines = false;
    DebugRenderer::Get().BeginFrame();

    auto view = ctx.scene->GetRegistry().view<NavMeshSurfaceComponent>();
    for (auto entity : view)
    {
        if (!ctx.scene->IsEntityActive(entity))
            continue;

        auto& surface = view.get<NavMeshSurfaceComponent>(entity);
        if (!surface.IsBaked())
        {
            if (m_AutoBakeAttempted.insert(static_cast<uint32_t>(entity)).second)
                NavigationSystem::BakeSurface(*ctx.scene, surface);
        }

        if (!surface.IsBaked())
            continue;

        NavigationSystem::DrawDebugSurface(surface);
        hasLines = true;
    }

    if (!hasLines)
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexRes->id, 0);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);

    glm::mat4 editorViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
    DebugRenderer::Get().EndFrame(editorViewProj);

    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
