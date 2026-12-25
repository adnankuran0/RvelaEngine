#include "editorpch.h"
#include "Core/ProjectManager.h"
#include "Viewport.h"
#include <unordered_set>
#include <iostream>
#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include "ImGui/ImGuizmo.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/matrix_decompose.hpp>
#include "Renderer/RenderLayer.h"
#include "Scene/Systems/TransformSystem.h"
#include "Renderer/DebugRenderer.h"
#include "Input/Input.h"
#include "Render/EditorCamera.h"
#include "SelectionManager.h"
#include "Render/GizmoPass.h"
#include "EditorSettings.h"
#include "EditorSelection.h"
#include "EditorUtils.h"
#include "EditorActions.h"
#include "Scene/Entity.h"
#include "Scene/Components/PrefabComponent.h"
#include "PrefabEditManager.h"
#include "Commands/CommandHistory.h"
#include "Commands/TransformCommand.h"
#include "Commands/RectTransformCommand.h"
#include "Commands/EntityLifecycleCommands.h"
#include "UI/UILayout.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/DirectionalLightComponent.h"
#include "Scene/Components/PointLightComponent.h"
#include "Scene/Components/SpotLightComponent.h"
#include "Scene/Components/AudioEmitterComponent.h"
#include "Scene/Components/ParticleEmitterComponent.h"
#include "Scene/Components/DecalComponent.h"
#include "Scene/Components/ReflectionProbeComponent.h"
#include "Scene/Components/UIComponents.h"
#include "Scene/Components/ColliderComponents.h"
#include "Scene/Components/RigidbodyComponent.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/MaterialComponent.h"
#include "Scene/Components/ScriptComponent.h"
#include "Scene/Components/SkeletalMeshComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "GUI/Panels/Terrain/TerrainBrushController.h"
#include "Scene/SceneSerializer.h"
#include "Commands/ComponentCommands.h"
#include "Script/ScriptPropertyRegistry.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetMeta.h"
#include "Math/RvelaMath.h"
#include "Math/Intersection.h"
#include "Physics/PhysicsSystem.h"
#include "Physics/PhysicsWorld.h"
#include "Style.h"

using namespace rv;

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

bool Viewport::ContainsPoint(const glm::vec2& point) const
{
	if (!m_IsOpen)
		return false;
	return point.x >= m_PanelPosition.x && point.x <= m_PanelPosition.x + m_PanelSize.x &&
		point.y >= m_PanelPosition.y && point.y <= m_PanelPosition.y + m_PanelSize.y;
}


void Viewport::SetGizmoOperation(ImGuizmo::OPERATION operation)
{
    m_CurrentGizmoOperation = operation;
    TerrainBrush::GetToolState().activeTab = TerrainToolTab::None;
}

void Viewport::Draw(Engine* engine, bool orbitDragActive, entt::entity terrainBrushTarget)
{
    if (!m_IsOpen)
    {
        TerrainBrushController::HandleViewportBrush(engine, entt::null, {}, {}, true);
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const bool viewportVisible = ImGui::Begin("Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (!viewportVisible)
        terrainBrushTarget = entt::null;
    {
        m_PanelPosition = ImGui::GetWindowPos();
        m_PanelSize = ImGui::GetWindowSize();
        m_SelectRootEntity = EditorSettings::Get().ViewportSettings.SelectRootEntity;
        const bool isPlaying = engine->GetActiveScene().GetState() == SceneState::PLAY;
        const bool viewportHasFocus = ImGui::IsWindowFocused();
        const bool capturedGameplayKeepsFocus = Input::IsGameplayInputEnabled() && Input::IsMouseCaptured();
        Input::SetGameplayInputEnabled(isPlaying && (viewportHasFocus || capturedGameplayKeepsFocus));

        ImVec2 viewportSize = ImGui::GetContentRegionAvail();
        viewportSize.x = std::max(viewportSize.x, 1.0f);
        viewportSize.y = std::max(viewportSize.y, 1.0f);

        StretchMode stretchMode = StretchMode::Viewport;
        StretchAspect stretchAspect = StretchAspect::Keep;
        uint32_t vpW = 1920;
        uint32_t vpH = 1080;

        if (ProjectManager::IsProjectLoaded())
        {
            const auto& settings = ProjectManager::GetActiveProject()->GetSettings();
            stretchMode = settings.stretchMode;
            stretchAspect = settings.stretchAspect;
            vpW = settings.viewportWidth > 0 ? settings.viewportWidth : 1920;
            vpH = settings.viewportHeight > 0 ? settings.viewportHeight : 1080;
        }

        uint32_t targetRenderW = vpW;
        uint32_t targetRenderH = vpH;

        if (stretchMode == StretchMode::Disabled || stretchMode == StretchMode::CanvasItems)
        {
            targetRenderW = static_cast<uint32_t>(viewportSize.x);
            targetRenderH = static_cast<uint32_t>(viewportSize.y);
        }
        else //Viewport
        {
            if (stretchAspect == StretchAspect::Expand)
            {
                float winAspect = viewportSize.x / viewportSize.y;
                float vpAspect = static_cast<float>(vpW) / static_cast<float>(vpH);
                if (winAspect > vpAspect)
                {
                    targetRenderW = static_cast<uint32_t>(std::max(1.0f, std::round(static_cast<float>(vpH) * winAspect)));
                    targetRenderH = vpH;
                }
                else
                {
                    targetRenderW = vpW;
                    targetRenderH = static_cast<uint32_t>(std::max(1.0f, std::round(static_cast<float>(vpW) / winAspect)));
                }
            }
            else if (stretchAspect == StretchAspect::KeepWidth)
            {
                targetRenderW = vpW;
                float aspect = viewportSize.x / viewportSize.y;
                targetRenderH = static_cast<uint32_t>(std::max(1.0f, std::round(static_cast<float>(vpW) / aspect)));
            }
            else if (stretchAspect == StretchAspect::KeepHeight)
            {
                targetRenderH = vpH;
                float aspect = viewportSize.x / viewportSize.y;
                targetRenderW = static_cast<uint32_t>(std::max(1.0f, std::round(static_cast<float>(vpH) * aspect)));
            }
            else
            {
                targetRenderW = vpW;
                targetRenderH = vpH;
            }
        }

        engine->GetRenderLayer().SetTargetResolution(targetRenderW, targetRenderH);

        const float textureWidth = static_cast<float>(targetRenderW);
        const float textureHeight = static_cast<float>(targetRenderH);
        const float textureAspect = textureWidth / textureHeight;

        ImVec2 displaySize = viewportSize;
        if (stretchMode == StretchMode::Disabled)
        {
            displaySize = ImVec2(textureWidth, textureHeight);
        }
        else if (stretchMode == StretchMode::Viewport)
        {
            if (stretchAspect == StretchAspect::Ignore || stretchAspect == StretchAspect::Expand)
            {
                displaySize = viewportSize;
            }
            else
            {
                if (viewportSize.x / viewportSize.y > textureAspect) {
                    displaySize.y = viewportSize.y;
                    displaySize.x = viewportSize.y * textureAspect;
                }
                else {
                    displaySize.x = viewportSize.x;
                    displaySize.y = viewportSize.x / textureAspect;
                }
            }
        }
        else // CanvasItems
        {
            displaySize = viewportSize;
        }

        ImVec2 displayPos = ImGui::GetCursorScreenPos();
        displayPos.x += (viewportSize.x - displaySize.x) * 0.5f;
        displayPos.y += (viewportSize.y - displaySize.y) * 0.5f;

        ImTextureID textureID = (ImTextureID)(uintptr_t)engine->GetRenderLayer().GetRenderPipeline().GetFinalTexture();

        ImGui::GetWindowDrawList()->AddImage(
            textureID,
            displayPos,
            ImVec2(displayPos.x + displaySize.x, displayPos.y + displaySize.y),
            ImVec2(0, 1),
            ImVec2(1, 0),
            IM_COL32_WHITE
        );

        const SceneState curState = engine->GetActiveScene().GetState();
        if (curState == SceneState::PLAY || curState == SceneState::PAUSE)
        {
            const ThemeTokens& tokens = GetThemeTokens();
            ImVec4 borderCol = (curState == SceneState::PLAY) ? tokens.Success : tokens.Warning;
            borderCol.w = 0.85f;
            ImGui::GetWindowDrawList()->AddRect(
                displayPos,
                ImVec2(displayPos.x + displaySize.x, displayPos.y + displaySize.y),
                ImGui::ColorConvertFloat4ToU32(borderCol),
                0.0f,
                0,
                2.5f);
        }

        ImVec2 mousePos = ImGui::GetIO().MousePos;
        if (displaySize.x > 0.0f && displaySize.y > 0.0f)
        {
            float normX = (mousePos.x - displayPos.x) / displaySize.x;
            float normY = (mousePos.y - displayPos.y) / displaySize.y;
            Input::SetViewportMousePos(glm::vec2(normX * textureWidth, normY * textureHeight));
        }

        const bool altHeld = ImGui::IsKeyDown(ImGuiKey_LeftAlt) || ImGui::IsKeyDown(ImGuiKey_RightAlt);
        const bool suppressViewportEditing = altHeld || orbitDragActive;
        if (suppressViewportEditing)
        {
            m_WasGizmoUsing = false;
            m_WasUIGizmo = false;
            m_InitialTransforms.clear();
            m_InitialRectTransforms.clear();
            m_SelectionBoxPotential = false;
            m_SelectionBoxActive = false;
        }
        else
        {
            if (curState == SceneState::EDIT || curState == SceneState::PAUSE)
            {
                if (ImGui::IsWindowFocused() || ImGui::IsWindowHovered())
                {
                    if (!ImGui::GetIO().WantTextInput && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ImGuizmo::IsUsing())
                    {
                        if (ImGui::IsKeyPressed(ImGuiKey_T))
                        {
                            m_CurrentGizmoMode = (m_CurrentGizmoMode == ImGuizmo::WORLD) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
                            EditorSettings::Get().UpdateFromViewport(*this);
                            EditorSettings::Get().Save();
                        }
                        if (ImGui::IsKeyPressed(ImGuiKey_Q)) SetGizmoOperation(static_cast<ImGuizmo::OPERATION>(-1));
                        if (ImGui::IsKeyPressed(ImGuiKey_W)) SetGizmoOperation(ImGuizmo::TRANSLATE);
                        if (ImGui::IsKeyPressed(ImGuiKey_E)) SetGizmoOperation(ImGuizmo::ROTATE);
                        if (ImGui::IsKeyPressed(ImGuiKey_R)) SetGizmoOperation(ImGuizmo::SCALE);
                        if (ImGui::IsKeyPressed(ImGuiKey_G))
                        {
                            m_DrawGizmos = !m_DrawGizmos;
                            GizmoPass::s_Enabled = m_DrawGizmos;
                            EditorSettings::Get().UpdateFromViewport(*this);
                            EditorSettings::Get().Save();
                        }
                    }
                }
            }
            if (!TerrainBrushController::IsBrushModeActive(engine->GetActiveScene(), terrainBrushTarget))
                DrawGizmos(engine, displayPos, displaySize);
            else
            {
                m_WasGizmoUsing = false;
                m_WasUIGizmo = false;
                m_InitialTransforms.clear();
                m_InitialRectTransforms.clear();
            }
        }
        if (curState == SceneState::EDIT || curState == SceneState::PAUSE)
        {
            DrawToolbar(engine, displayPos, displaySize);
            DrawOrientationGizmo(engine, displayPos, displaySize);
            if (curState == SceneState::EDIT)
                DrawPrefabBanner(engine, displayPos, displaySize);
        }

        const bool terrainBrushActive = !suppressViewportEditing &&
            TerrainBrushController::IsBrushModeActive(engine->GetActiveScene(), terrainBrushTarget);
        if (terrainBrushActive)
        {
            m_SelectionBoxPotential = false;
            m_SelectionBoxActive = false;
            const float gizmoSize = 96.0f;
            const float margin = 10.0f;
            bool overOrient = mousePos.x >= (displayPos.x + displaySize.x - gizmoSize - margin) &&
                mousePos.x <= (displayPos.x + displaySize.x - margin) &&
                mousePos.y >= (displayPos.y + margin) &&
                mousePos.y <= (displayPos.y + margin + gizmoSize);
            bool overLeft = mousePos.x >= (displayPos.x + 10.0f) &&
                mousePos.x <= (displayPos.x + 10.0f + 308.0f) &&
                mousePos.y >= (displayPos.y + 10.0f) &&
                mousePos.y <= (displayPos.y + 10.0f + 32.0f);
            float rightX = displayPos.x + displaySize.x - margin - gizmoSize - 8.0f - 206.0f;
            bool overRight = mousePos.x >= rightX && mousePos.x <= (rightX + 206.0f) &&
                mousePos.y >= (displayPos.y + margin) && mousePos.y <= (displayPos.y + margin + 32.0f);
            TerrainBrushController::HandleViewportBrush(engine, terrainBrushTarget, displayPos, displaySize, overOrient || overLeft || overRight);
        }
        else
        {
            TerrainBrushController::HandleViewportBrush(engine, entt::null, displayPos, displaySize, true);
            if (!suppressViewportEditing)
                HandleSelection(engine, displayPos, displaySize);
        }
        DrawOverlayStats(engine, displayPos, displaySize);
        DrawDebugBufferBadge(engine, displayPos, displaySize);

        if (ImGui::BeginDragDropTargetCustom(ImGui::GetCurrentWindow()->Rect(), ImGui::GetID("ViewportDropTarget")))
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect))
            {
                if (payload->Data && payload->DataSize > 0)
                {
                    std::string pathStr((const char*)payload->Data);

                    bool isScript = pathStr.ends_with(".lua");
                    bool isTerrain = pathStr.ends_with(".rterrain");
                    bool isMaterial = pathStr.ends_with(".rmat") || pathStr.ends_with(".Material");
                    if (!isMaterial && pathStr.find('#') != std::string::npos)
                    {
                        AssetUUID subUUID = EditorUtils::ReadUUIDFromMeta(pathStr);
                        if (subUUID.IsValid())
                        {
                            auto hashPos = pathStr.find('#');
                            auto basePath = pathStr.substr(0, hashPos);
                            auto metaPath = AssetMeta::GetMetaPath(basePath);
                            AssetMeta meta;
                            if (meta.LoadFromFile(metaPath))
                            {
                                for (const auto& sub : meta.subAssets)
                                {
                                    if (sub.uuid == subUUID && sub.type == "Material")
                                    {
                                        isMaterial = true;
                                        break;
                                    }
                                }
                            }
                        }
                    }

                    bool isPrefab = false;
                    std::string prefabPath = pathStr;
                    if (!isScript && !isMaterial && !isTerrain)
                    {
                        if (!prefabPath.ends_with(".rprefab"))
                        {
                            std::filesystem::path p(prefabPath);
                            auto candidate = p;
                            candidate.replace_extension(".rprefab");
                            if (std::filesystem::exists(candidate))
                                prefabPath = candidate.string();
                        }
                        if (prefabPath.ends_with(".rprefab"))
                        {
                            isPrefab = true;
                        }
                    }

                    ImVec2 mousePos = ImGui::GetIO().MousePos;
                    entt::entity hoveredEntity = entt::null;
                    if (displaySize.x > 0.0f && displaySize.y > 0.0f)
                    {
                        glm::vec2 mouseViewportPos = { mousePos.x - displayPos.x, mousePos.y - displayPos.y };
                        if (mouseViewportPos.x >= 0.0f && mouseViewportPos.x <= displaySize.x &&
                            mouseViewportPos.y >= 0.0f && mouseViewportPos.y <= displaySize.y)
                        {
                            auto& context = engine->GetRenderLayer().GetRenderContext();
                            float fboWidth = context.viewportWidth;
                            float fboHeight = context.viewportHeight;
                            if (fboWidth > 0 && fboHeight > 0)
                            {
                                float normX = std::clamp(mouseViewportPos.x / displaySize.x, 0.0f, 1.0f);
                                float normY = std::clamp(mouseViewportPos.y / displaySize.y, 0.0f, 1.0f);

                                uint32_t fboX = static_cast<uint32_t>(normX * (fboWidth - 1));
                                uint32_t fboY = static_cast<uint32_t>((1.0f - normY) * (fboHeight - 1));

                                uint32_t pickedID = m_SelectionManager ? m_SelectionManager->Pick(fboX, fboY) : 0;
                                if (pickedID != 0)
                                {
                                    entt::entity e = static_cast<entt::entity>(pickedID);
                                    if (engine->GetActiveScene().GetRegistry().valid(e))
                                    {
                                        hoveredEntity = e;
                                    }
                                }
                            }
                        }
                    }

                    static entt::entity s_LastHoveredEntity = entt::null;
                    if (hoveredEntity != entt::null)
                    {
                        s_LastHoveredEntity = hoveredEntity;
                    }
                    else if (payload->IsDelivery() && s_LastHoveredEntity != entt::null && engine->GetActiveScene().GetRegistry().valid(s_LastHoveredEntity))
                    {
                        hoveredEntity = s_LastHoveredEntity;
                    }

                    if (payload->IsDelivery())
                    {
                        s_LastHoveredEntity = entt::null;
                        Scene& scene = engine->GetActiveScene();
                        AssetDropKind dropKind = EditorActions::ClassifyAssetPath(pathStr);

                        if (dropKind == AssetDropKind::Material)
                        {
                            if (hoveredEntity != entt::null)
                            {
                                entt::entity targetEntity = hoveredEntity;
                                if (!scene.HasComponent<MeshComponent>(targetEntity) &&
                                    !scene.HasComponent<SkeletalMeshComponent>(targetEntity) &&
                                    !scene.HasComponent<MaterialComponent>(targetEntity))
                                {
                                    entt::entity root = ResolveRootEntity(engine, hoveredEntity);
                                    if (scene.HasComponent<MeshComponent>(root) ||
                                        scene.HasComponent<SkeletalMeshComponent>(root) ||
                                        scene.HasComponent<MaterialComponent>(root))
                                    {
                                        targetEntity = root;
                                    }
                                }
                                EditorActions::AssignMaterialToEntity(scene, targetEntity, pathStr);
                            }
                            else
                            {
                                LOG_WARN("[Viewport] No entity under cursor to assign material: {}", pathStr);
                            }
                        }
                        else if (dropKind == AssetDropKind::Script)
                        {
                            if (hoveredEntity != entt::null)
                            {
                                entt::entity targetEntity = ResolveRootEntity(engine, hoveredEntity);
                                EditorActions::AttachScriptToEntity(scene, targetEntity, pathStr);
                            }
                            else
                            {
                                LOG_WARN("[Viewport] No entity under cursor to attach script: {}", pathStr);
                            }
                        }
                        else if (dropKind == AssetDropKind::Terrain || dropKind == AssetDropKind::Prefab)
                        {
                            glm::vec3 spawnPos = CalculateSpawnPosition(engine, mousePos, displayPos, displaySize);
                            EditorActions::InstantiateAssetInScene(scene, pathStr, spawnPos);
                        }
                    }
                    else // Preview mode
                    {
                        std::filesystem::path p(pathStr);
                        std::string assetName = p.filename().string();
                        if (pathStr.find('#') != std::string::npos)
                            assetName = pathStr.substr(pathStr.find('#') + 1);

                        if (isMaterial)
                        {
                            if (hoveredEntity != entt::null)
                            {
                                entt::entity targetEntity = hoveredEntity;
                                Scene& scene = engine->GetActiveScene();
                                if (!scene.HasComponent<MeshComponent>(targetEntity) &&
                                    !scene.HasComponent<SkeletalMeshComponent>(targetEntity) &&
                                    !scene.HasComponent<MaterialComponent>(targetEntity))
                                {
                                    entt::entity root = ResolveRootEntity(engine, hoveredEntity);
                                    if (scene.HasComponent<MeshComponent>(root) ||
                                        scene.HasComponent<SkeletalMeshComponent>(root) ||
                                        scene.HasComponent<MaterialComponent>(root))
                                    {
                                        targetEntity = root;
                                    }
                                }
                                std::string entityName = scene.HasComponent<TagComponent>(targetEntity) ?
                                    scene.GetComponent<TagComponent>(targetEntity).tag : "Entity";
                                ImGui::SetTooltip("Assign Material '%s' to '%s'", assetName.c_str(), entityName.c_str());
                            }
                            else
                            {
                                ImGui::SetTooltip("Assign Material '%s' (hover over an object)", assetName.c_str());
                            }
                        }
                        else if (isScript)
                        {
                            if (hoveredEntity != entt::null)
                            {
                                entt::entity targetEntity = ResolveRootEntity(engine, hoveredEntity);
                                Scene& scene = engine->GetActiveScene();
                                std::string entityName = scene.HasComponent<TagComponent>(targetEntity) ?
                                    scene.GetComponent<TagComponent>(targetEntity).tag : "Entity";
                                ImGui::SetTooltip("Attach Script '%s' to '%s'", assetName.c_str(), entityName.c_str());
                            }
                            else
                            {
                                ImGui::SetTooltip("Attach Script '%s' (hover over an object)", assetName.c_str());
                            }
                        }
                        else if (isTerrain)
                        {
                            std::string terrainName = std::filesystem::path(pathStr).stem().string();
                            ImGui::SetTooltip("Instantiate Terrain '%s'", terrainName.c_str());
                        }
                        else if (isPrefab)
                        {
                            std::string prefabName = std::filesystem::path(prefabPath).stem().string();
                            ImGui::SetTooltip("Instantiate Prefab '%s'", prefabName.c_str());
                        }
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }

        if (m_PendingContextMenu)
        {
            m_PendingContextMenu = false;

            const float gizmoSize = 96.0f;
            const float margin = 10.0f;
            bool isOverOrientationGizmo = m_ContextMenuMousePos.x >= (displayPos.x + displaySize.x - gizmoSize - margin) &&
                m_ContextMenuMousePos.x <= (displayPos.x + displaySize.x - margin) &&
                m_ContextMenuMousePos.y >= (displayPos.y + margin) &&
                m_ContextMenuMousePos.y <= (displayPos.y + margin + gizmoSize);

            const float leftToolbarWidth = 308.0f;
            const float leftToolbarHeight = 32.0f;
            bool isOverLeftToolbar = m_ContextMenuMousePos.x >= (displayPos.x + 10.0f) &&
                m_ContextMenuMousePos.x <= (displayPos.x + 10.0f + leftToolbarWidth) &&
                m_ContextMenuMousePos.y >= (displayPos.y + 10.0f) &&
                m_ContextMenuMousePos.y <= (displayPos.y + 10.0f + leftToolbarHeight);

            const float rightToolbarWidth = 206.0f;
            const float rightToolbarHeight = 32.0f;
            float rightToolbarX = displayPos.x + displaySize.x - margin - gizmoSize - 8.0f - rightToolbarWidth;
            bool isOverRightToolbar = m_ContextMenuMousePos.x >= rightToolbarX &&
                m_ContextMenuMousePos.x <= (rightToolbarX + rightToolbarWidth) &&
                m_ContextMenuMousePos.y >= (displayPos.y + margin) &&
                m_ContextMenuMousePos.y <= (displayPos.y + margin + rightToolbarHeight);

            bool isOverStats = false;
            if (m_ShowStatistics)
            {
                const float statsW = 240.0f;
                const float statsH = 260.0f;
                float statsY = (engine->GetActiveScene().GetState() == SceneState::EDIT || engine->GetActiveScene().GetState() == SceneState::PAUSE) ? 115.0f : 14.0f;
                isOverStats = m_ContextMenuMousePos.x >= (displayPos.x + displaySize.x - statsW - 14.0f) &&
                    m_ContextMenuMousePos.x <= (displayPos.x + displaySize.x - 14.0f) &&
                    m_ContextMenuMousePos.y >= (displayPos.y + statsY) &&
                    m_ContextMenuMousePos.y <= (displayPos.y + statsY + statsH);
            }

            bool isBlockedByGizmo = m_GizmoDrawnThisFrame && (ImGuizmo::IsOver() || ImGuizmo::IsUsing());
            if (!isOverOrientationGizmo && !isOverLeftToolbar && !isOverRightToolbar && !isOverStats && !isBlockedByGizmo)
            {
                m_ContextSpawnPos = CalculateSpawnPosition(engine, m_ContextMenuMousePos, displayPos, displaySize);
                ImGui::OpenPopup("ViewportContextMenu");
            }
        }

        DrawContextMenu(engine, displayPos, displaySize);
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

glm::vec3 Viewport::CalculateSpawnPosition(Engine* engine, const ImVec2& mousePos, const ImVec2& displayPos, const ImVec2& displaySize)
{
    m_ContextSpawnNormal = std::nullopt;

    auto* cam = m_EditorCamera;
    if (!cam)
        return glm::vec3(0.0f);

    glm::vec3 spawnPos = cam->Position + cam->Front * 5.0f;

    if (displaySize.x <= 0.0f || displaySize.y <= 0.0f)
        return spawnPos;

    float mouseX = std::clamp(mousePos.x - displayPos.x, 0.0f, displaySize.x);
    float mouseY = std::clamp(mousePos.y - displayPos.y, 0.0f, displaySize.y);

    float ndcX = (2.0f * mouseX) / displaySize.x - 1.0f;
    float ndcY = 1.0f - (2.0f * mouseY) / displaySize.y;

    glm::mat4 invVP = glm::inverse(cam->GetProjectionMatrix() * cam->GetViewMatrix());
    glm::vec4 nearPoint = invVP * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    glm::vec4 farPoint = invVP * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);

    if (nearPoint.w == 0.0f || farPoint.w == 0.0f)
        return spawnPos;

    glm::vec3 rayOrigin = glm::vec3(nearPoint) / nearPoint.w;
    glm::vec3 rayEnd = glm::vec3(farPoint) / farPoint.w;
    glm::vec3 rayDir = glm::normalize(rayEnd - rayOrigin);

    auto& scene = engine->GetActiveScene();

    Physics::RaycastResult hit = scene.GetPhysicsSystem().GetPhysicsWorld().Raycast(rayOrigin, rayDir, 2000.0f);
    if (hit.hit)
    {
        m_ContextSpawnNormal = hit.normal;
        return hit.point;
    }

    auto& context = engine->GetRenderLayer().GetRenderContext();
    float fboWidth = context.viewportWidth;
    float fboHeight = context.viewportHeight;
    float normX = std::clamp(mouseX / displaySize.x, 0.0f, 1.0f);
    float normY = std::clamp(mouseY / displaySize.y, 0.0f, 1.0f);
    uint32_t fboX = static_cast<uint32_t>(normX * (fboWidth - 1));
    uint32_t fboY = static_cast<uint32_t>((1.0f - normY) * (fboHeight - 1));
    uint32_t pickedID = m_SelectionManager ? m_SelectionManager->Pick(fboX, fboY) : 0;

    if (pickedID != 0)
    {
        entt::entity pickedEntity = static_cast<entt::entity>(pickedID);
        if (scene.GetRegistry().valid(pickedEntity) && scene.HasComponent<TransformComponent>(pickedEntity))
        {
            const auto& tc = scene.GetComponent<TransformComponent>(pickedEntity);
            glm::mat4 worldMat = tc.GetWorldMatrix();

            if (scene.HasComponent<TerrainComponent>(pickedEntity))
            {
                auto& terrainComp = scene.GetComponent<TerrainComponent>(pickedEntity);
                auto terrainAsset = terrainComp.GetTerrainAsset();
                if (terrainAsset && terrainAsset->IsValid())
                {
                    glm::mat4 invWorld = glm::inverse(worldMat);
                    glm::vec3 localRayOrigin = glm::vec3(invWorld * glm::vec4(rayOrigin, 1.0f));
                    glm::vec3 localRayDir = glm::normalize(glm::vec3(invWorld * glm::vec4(rayDir, 0.0f)));
                    float hitT = 0.0f;
                    glm::vec3 localHitPos(0.0f);
                    if (terrainAsset->RaycastLocal(localRayOrigin, localRayDir, 15000.0f, hitT, localHitPos))
                    {
                        glm::vec3 worldHitPos = glm::vec3(worldMat * glm::vec4(localHitPos, 1.0f));
                        m_ContextSpawnNormal = terrainComp.GetNormalAt(tc, worldHitPos.x, worldHitPos.z);
                        return worldHitPos;
                    }
                }
            }

            if (scene.HasComponent<MeshComponent>(pickedEntity))
            {
                auto& mc = scene.GetComponent<MeshComponent>(pickedEntity);
                auto mesh = mc.GetMesh();
                if (mesh && mesh->IsValid())
                {
                    glm::mat4 invWorld = glm::inverse(worldMat);
                    glm::vec3 localRayOrigin = glm::vec3(invWorld * glm::vec4(rayOrigin, 1.0f));
                    glm::vec3 localRayDir = glm::normalize(glm::vec3(invWorld * glm::vec4(rayDir, 0.0f)));

                    auto verts = mesh->GetVertices();
                    auto indices = mesh->GetIndices();
                    float closestT = std::numeric_limits<float>::max();
                    glm::vec3 localHitNormal(0.0f, 1.0f, 0.0f);
                    bool hitAny = false;

                    for (size_t i = 0; i + 2 < indices.size(); i += 3)
                    {
                        const auto& v0 = verts[indices[i]].position;
                        const auto& v1 = verts[indices[i + 1]].position;
                        const auto& v2 = verts[indices[i + 2]].position;
                        float t = 0.0f;
                        if (rv::math::RayIntersectsTriangle(localRayOrigin, localRayDir, v0, v1, v2, t))
                        {
                            if (t > 0.0f && t < closestT)
                            {
                                closestT = t;
                                hitAny = true;
                                localHitNormal = glm::normalize(glm::cross(v1 - v0, v2 - v0));
                            }
                        }
                    }

                    if (hitAny)
                    {
                        glm::vec3 localHitPos = localRayOrigin + localRayDir * closestT;
                        glm::vec3 worldHitPos = glm::vec3(worldMat * glm::vec4(localHitPos, 1.0f));
                        glm::vec3 worldNormal = glm::normalize(glm::mat3(glm::transpose(invWorld)) * localHitNormal);
                        m_ContextSpawnNormal = worldNormal;
                        return worldHitPos;
                    }
                }
            }

            glm::vec3 entityPos = tc.GetWorldPosition();
            glm::vec3 planeNormal = -cam->Front;
            float denom = glm::dot(rayDir, planeNormal);
            if (std::abs(denom) > 1e-4f)
            {
                float t = glm::dot(entityPos - rayOrigin, planeNormal) / denom;
                if (t > 0.0f)
                {
                    m_ContextSpawnNormal = glm::vec3(0.0f, 1.0f, 0.0f);
                    return rayOrigin + rayDir * t;
                }
            }
        }
    }

    if (std::abs(rayDir.y) > 0.001f)
    {
        float t = -rayOrigin.y / rayDir.y;
        if (t > 0.0f && t < 1000.0f)
        {
            m_ContextSpawnNormal = glm::vec3(0.0f, 1.0f, 0.0f);
            return rayOrigin + rayDir * t;
        }
    }

    return rayOrigin + rayDir * 5.0f;
}


void Viewport::DrawContextMenu(Engine* engine, const ImVec2& displayPos, const ImVec2& displaySize)
{
    if (ImGui::BeginPopup("ViewportContextMenu"))
    {
        auto& scene = engine->GetActiveScene();
        EntityCreationOptions opts;
        opts.spawnPosition = m_ContextSpawnPos;
        opts.surfaceNormal = m_ContextSpawnNormal;
        opts.useSpawnPosition = true;
        EditorActions::DrawCreateEntityMenu(scene, opts);
        ImGui::EndPopup();
    }
}
