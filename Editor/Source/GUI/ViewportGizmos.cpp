#include "editorpch.h"
#include "Viewport.h"
#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include "ImGui/ImGuizmo.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/quaternion.hpp>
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
#include "Scene/Entity.h"
#include "Scene/Components/PrefabComponent.h"
#include "PrefabEditManager.h"
#include "Commands/CommandHistory.h"
#include "Commands/TransformCommand.h"
#include "Commands/RectTransformCommand.h"
#include "Commands/EntityLifecycleCommands.h"
#include "UI/UILayout.h"
#include "Scene/Components/UIComponents.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/BoneAttachmentComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Math/RvelaMath.h"
#include "Style.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace rv;

void Viewport::DrawGizmos(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    m_GizmoDrawnThisFrame = false;

    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();
    const auto& selectedEntities = EditorSelection::Get().GetSelectedEntities();

    auto& scene = engine->GetActiveScene();
    auto& reg = scene.GetRegistry();

    bool hasTransform = selectedEntity != entt::null &&
        reg.valid(selectedEntity) &&
        (reg.any_of<TransformComponent>(selectedEntity) || reg.any_of<RectTransformComponent>(selectedEntity));

    bool canDrawGizmo = m_DrawGizmos &&
        hasTransform &&
        (scene.GetState() == SceneState::EDIT || scene.GetState() == SceneState::PAUSE);
    if (!canDrawGizmo)
    {
        m_WasGizmoUsing = false;
        m_WasUIGizmo = false;
        m_InitialTransforms.clear();
        m_InitialRectTransforms.clear();
        return;
    }

    m_GizmoDrawnThisFrame = true;

    bool isUI = false;
    if (reg.any_of<RectTransformComponent>(selectedEntity))
    {
        isUI = true;
        if (reg.any_of<UICanvasComponent>(selectedEntity))
        {
            const auto& canvas = reg.get<UICanvasComponent>(selectedEntity);
            if (canvas.mode == CanvasMode::WorldSpace)
                isUI = false;
        }
    }

    if (isUI)
    {
        if (m_WasGizmoUsing && !m_WasUIGizmo)
        {
            m_WasGizmoUsing = false;
            m_InitialTransforms.clear();
        }
        DrawUIGizmos(engine, displayPos, displaySize);
        return;
    }
    else
    {
        if (m_WasGizmoUsing && m_WasUIGizmo)
        {
            m_WasGizmoUsing = false;
            m_WasUIGizmo = false;
            m_InitialRectTransforms.clear();
        }
    }

    ImGuizmo::BeginFrame();
    bool isOrtho = engine->GetCamera() && (engine->GetCamera()->ProjectionType == Camera::Projection::Orthographic);
    ImGuizmo::SetOrthographic(isOrtho);
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(displayPos.x, displayPos.y, displaySize.x, displaySize.y);

    auto& tc = reg.get<TransformComponent>(selectedEntity);

    auto isAncestorSelected = [&](entt::entity candidate) -> bool {
        entt::entity cur = candidate;
        while (cur != entt::null && reg.valid(cur) && scene.HasComponent<SceneTreeComponent>(cur))
        {
            entt::entity parent = scene.GetComponent<SceneTreeComponent>(cur).parent;
            if (parent == entt::null || parent == scene.GetRootEntity()) break;
            if (std::find(selectedEntities.begin(), selectedEntities.end(), parent) != selectedEntities.end())
                return true;
            cur = parent;
        }
        return false;
    };

    bool isMultiSelect = selectedEntities.size() > 1;


    if (!m_WasGizmoUsing)
    {
        if (isMultiSelect)
        {
            glm::vec3 groupCenter(0.0f);
            int validCount = 0;
            for (auto e : selectedEntities)
            {
                if (e != entt::null && reg.valid(e) && reg.any_of<TransformComponent>(e) && !isAncestorSelected(e))
                {
                    groupCenter += reg.get<TransformComponent>(e).GetWorldPosition();
                    validCount++;
                }
            }

            if (validCount > 0)
                groupCenter /= static_cast<float>(validCount);
            else
                groupCenter = tc.GetWorldPosition();

            if (m_CurrentGizmoMode == ImGuizmo::LOCAL)
                m_ActiveGizmoMatrix = glm::translate(glm::mat4(1.0f), groupCenter) * glm::mat4_cast(tc.GetWorldRotation());
            else
                m_ActiveGizmoMatrix = glm::translate(glm::mat4(1.0f), groupCenter);
        }
        else
        {
            m_ActiveGizmoMatrix = tc.GetWorldMatrix();
        }
    }

    glm::mat4 preManipulateMatrix = m_ActiveGizmoMatrix;

    glm::mat4 view = engine->GetCamera()->GetViewMatrix();
    glm::mat4 projection = engine->GetCamera()->GetProjectionMatrix();



    ImGuizmo::GetStyle().RotationLineThickness = 3.0f;
    ImGuizmo::GetStyle().ScaleLineCircleSize = 5.0f;
    ImGuizmo::GetStyle().ScaleLineThickness = 3.0f;
    ImGuizmo::GetStyle().TranslationLineArrowSize = 5.0f;
    ImGuizmo::GetStyle().TranslationLineThickness = 3.0f;

    bool isCtrlDown = ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl);
    bool useSnap = m_EnableSnap ? !isCtrlDown : isCtrlDown;

    float snapTranslate[3] = { m_snapTranslate, m_snapTranslate, m_snapTranslate };
    float snapScale[3] = { m_snapScale, m_snapScale, m_snapScale };
    float snapRotate[3] = { m_snapRotate, m_snapRotate, m_snapRotate };

    if (m_CurrentGizmoOperation == ImGuizmo::TRANSLATE)
    {
        ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection),
            m_CurrentGizmoOperation, m_CurrentGizmoMode,
            glm::value_ptr(m_ActiveGizmoMatrix), nullptr,
            useSnap ? snapTranslate : nullptr);
    }
    else if (m_CurrentGizmoOperation == ImGuizmo::ROTATE)
    {
        ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection),
            m_CurrentGizmoOperation, m_CurrentGizmoMode,
            glm::value_ptr(m_ActiveGizmoMatrix), nullptr,
            useSnap ? snapRotate : nullptr);
    }
    else if (m_CurrentGizmoOperation == ImGuizmo::SCALE)
    {
        ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection),
            m_CurrentGizmoOperation, m_CurrentGizmoMode,
            glm::value_ptr(m_ActiveGizmoMatrix), nullptr,
            useSnap ? snapScale : nullptr);
    }

    if (ImGuizmo::IsUsing())
    {
        if (!m_WasGizmoUsing)
        {
            m_InitialTransforms.clear();
            m_InitialGizmoMatrix = preManipulateMatrix;
            rv::math::DecomposeToQuat(m_InitialGizmoMatrix, m_InitialGizmoScale, m_InitialGizmoRot, m_InitialGizmoPos);

            for (auto e : selectedEntities)
            {
                if (e != entt::null && reg.valid(e) && reg.any_of<TransformComponent>(e))
                {
                    auto& eTc = reg.get<TransformComponent>(e);
                    InitialTransform initTr;
                    initTr.worldMatrix = eTc.GetWorldMatrix();
                    rv::math::DecomposeToQuat(initTr.worldMatrix, initTr.worldScale, initTr.worldRot, initTr.worldPos);
                    initTr.localPos = eTc.GetPosition();
                    initTr.localRot = eTc.GetRotation();
                    initTr.localScale = eTc.GetScale();
                    if (reg.any_of<UUIDComponent>(e))
                        initTr.uuid = reg.get<UUIDComponent>(e).uuid;
                    m_InitialTransforms[e] = initTr;
                }
            }
            m_WasGizmoUsing = true;
            engine->GetActiveScene().SetDirty(true);
        }

        auto applyWorldTransform = [&](entt::entity target, const glm::mat4& targetWorld) {
            if (!reg.valid(target) || !reg.any_of<TransformComponent>(target)) return;

            glm::mat4 parentWorld(1.0f);
            bool hasBoneParent = false;
            if (auto* attach = reg.try_get<BoneAttachmentComponent>(target))
            {
                if (attach->enabled && attach->targetEntityUUID != 0 && !attach->boneName.empty())
                {
                    entt::entity targetEnt = scene.GetEntityByUUID(EntityUUID(attach->targetEntityUUID));
                    if (targetEnt != entt::null && reg.valid(targetEnt))
                    {
                        auto* targetSkel = reg.try_get<SkeletonComponent>(targetEnt);
                        auto* targetTc = reg.try_get<TransformComponent>(targetEnt);
                        if (targetSkel && targetTc)
                        {
                            auto skelAsset = targetSkel->GetSkeleton();
                            if (skelAsset && skelAsset->IsValid())
                            {
                                int32_t boneIdx = skelAsset->FindBoneIndex(attach->boneName);
                                if (boneIdx >= 0 && static_cast<size_t>(boneIdx) < targetSkel->modelSpaceMatrices.size())
                                {
                                    glm::mat4 boneWorld = targetTc->GetWorldMatrix() * targetSkel->modelSpaceMatrices[boneIdx];
                                    if (!attach->inheritScale)
                                    {
                                        float lx = glm::length(glm::vec3(boneWorld[0]));
                                        float ly = glm::length(glm::vec3(boneWorld[1]));
                                        float lz = glm::length(glm::vec3(boneWorld[2]));
                                        if (lx > 1e-6f) boneWorld[0] /= lx;
                                        if (ly > 1e-6f) boneWorld[1] /= ly;
                                        if (lz > 1e-6f) boneWorld[2] /= lz;
                                    }
                                    parentWorld = boneWorld;
                                    hasBoneParent = true;
                                }
                            }
                        }
                    }
                }
            }
            if (!hasBoneParent && scene.HasComponent<SceneTreeComponent>(target))
            {
                auto& node = reg.get<SceneTreeComponent>(target);
                if (node.parent != entt::null && reg.valid(node.parent) && node.parent != scene.GetRootEntity())
                {
                    parentWorld = reg.get<TransformComponent>(node.parent).GetWorldMatrix();
                }
            }

            glm::mat4 localM = glm::inverse(parentWorld) * targetWorld;
            glm::vec3 lPos, lScale;
            glm::quat lRot;
            rv::math::DecomposeToQuat(localM, lScale, lRot, lPos);

            auto& targetTc = reg.get<TransformComponent>(target);
            targetTc.SetPosition(lPos);
            targetTc.SetScale(lScale);
            targetTc.SetRotation(lRot);
            targetTc.SetWorldMatrix(targetWorld);
            targetTc.SetDirty(true);
        };

        glm::vec3 curGizmoPos, curGizmoScale;
        glm::quat curGizmoRot;
        rv::math::DecomposeToQuat(m_ActiveGizmoMatrix, curGizmoScale, curGizmoRot, curGizmoPos);

        if (!isMultiSelect)
        {
            applyWorldTransform(selectedEntity, m_ActiveGizmoMatrix);
        }
        else
        {
            for (auto e : selectedEntities)
            {
                if (isAncestorSelected(e))
                    continue;

                auto it = m_InitialTransforms.find(e);
                if (it == m_InitialTransforms.end())
                    continue;

                const auto& initTr = it->second;

                if (m_CurrentGizmoOperation == ImGuizmo::TRANSLATE)
                {
                    glm::vec3 deltaPos = curGizmoPos - m_InitialGizmoPos;
                    glm::mat4 newWorld = initTr.worldMatrix;
                    newWorld[3] = glm::vec4(initTr.worldPos + deltaPos, 1.0f);
                    applyWorldTransform(e, newWorld);
                }
                else if (m_CurrentGizmoOperation == ImGuizmo::ROTATE)
                {
                    glm::quat deltaRot = curGizmoRot * glm::inverse(m_InitialGizmoRot);

                    if (m_CurrentGizmoMode == ImGuizmo::LOCAL)
                    {
                        glm::vec3 newPos = initTr.worldPos;
                        glm::quat newRot = deltaRot * initTr.worldRot;
                        glm::mat4 newWorld = glm::translate(glm::mat4(1.0f), newPos) * glm::mat4_cast(newRot) * glm::scale(glm::mat4(1.0f), initTr.worldScale);
                        applyWorldTransform(e, newWorld);
                    }
                    else
                    {
                        glm::vec3 offset = initTr.worldPos - m_InitialGizmoPos;
                        glm::vec3 newPos = m_InitialGizmoPos + deltaRot * offset;
                        glm::quat newRot = deltaRot * initTr.worldRot;
                        glm::mat4 newWorld = glm::translate(glm::mat4(1.0f), newPos) * glm::mat4_cast(newRot) * glm::scale(glm::mat4(1.0f), initTr.worldScale);
                        applyWorldTransform(e, newWorld);
                    }
                }
                else if (m_CurrentGizmoOperation == ImGuizmo::SCALE)
                {
                    glm::vec3 scaleFactor(1.0f);
                    if (std::abs(m_InitialGizmoScale.x) > 0.0001f) scaleFactor.x = curGizmoScale.x / m_InitialGizmoScale.x;
                    if (std::abs(m_InitialGizmoScale.y) > 0.0001f) scaleFactor.y = curGizmoScale.y / m_InitialGizmoScale.y;
                    if (std::abs(m_InitialGizmoScale.z) > 0.0001f) scaleFactor.z = curGizmoScale.z / m_InitialGizmoScale.z;

                    if (m_CurrentGizmoMode == ImGuizmo::LOCAL)
                    {
                        glm::vec3 newPos = initTr.worldPos;
                        glm::vec3 newScale = initTr.worldScale * scaleFactor;
                        glm::mat4 newWorld = glm::translate(glm::mat4(1.0f), newPos) * glm::mat4_cast(initTr.worldRot) * glm::scale(glm::mat4(1.0f), newScale);
                        applyWorldTransform(e, newWorld);
                    }
                    else
                    {
                        glm::vec3 offset = initTr.worldPos - m_InitialGizmoPos;
                        glm::vec3 newPos = m_InitialGizmoPos + offset * scaleFactor;
                        glm::vec3 newScale = initTr.worldScale * scaleFactor;
                        glm::mat4 newWorld = glm::translate(glm::mat4(1.0f), newPos) * glm::mat4_cast(initTr.worldRot) * glm::scale(glm::mat4(1.0f), newScale);
                        applyWorldTransform(e, newWorld);
                    }
                }
            }
        }

        scene.GetTransformSystem().Update();
    }
    else
    {
        if (m_WasGizmoUsing)
        {
            Scene& activeScene = engine->GetActiveScene();
            auto& currentReg = activeScene.GetRegistry();

            std::vector<EntityTransformRecord> beforeRecords;
            std::vector<EntityTransformRecord> afterRecords;

            for (const auto& [entityHandle, initTr] : m_InitialTransforms)
            {
                if (initTr.uuid != 0 && currentReg.valid(entityHandle) && currentReg.any_of<TransformComponent>(entityHandle))
                {
                    auto& curTc = currentReg.get<TransformComponent>(entityHandle);

                    bool changed = (curTc.GetPosition() != initTr.localPos) ||
                                   (curTc.GetRotation() != initTr.localRot) ||
                                   (curTc.GetScale() != initTr.localScale);

                    if (changed)
                    {
                        beforeRecords.push_back({ initTr.uuid, entityHandle, initTr.localPos, initTr.localRot, initTr.localScale });
                        afterRecords.push_back({ initTr.uuid, entityHandle, curTc.GetPosition(), curTc.GetRotation(), curTc.GetScale() });
                    }
                }
            }

            if (!beforeRecords.empty())
            {
                auto cmd = std::make_unique<TransformCommand>(&activeScene, beforeRecords, afterRecords);
                CommandHistory::Get().Execute(std::move(cmd));
            }

            activeScene.SetDirty(true);
            activeScene.GetTransformSystem().Update();
        }
        m_WasGizmoUsing = false;
        m_WasUIGizmo = false;
        m_InitialTransforms.clear();
        m_InitialRectTransforms.clear();
    }
}

void Viewport::DrawUIGizmos(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    entt::entity selectedEntity = EditorSelection::Get().GetPrimary();
    const auto& selectedEntities = EditorSelection::Get().GetSelectedEntities();

    auto& scene = engine->GetActiveScene();
    auto& reg = scene.GetRegistry();

    float targetW = (engine && engine->GetRenderLayer().GetTargetWidth() > 0)
        ? static_cast<float>(engine->GetRenderLayer().GetTargetWidth())
        : displaySize.x;
    float targetH = (engine && engine->GetRenderLayer().GetTargetHeight() > 0)
        ? static_cast<float>(engine->GetRenderLayer().GetTargetHeight())
        : displaySize.y;

    if (targetW <= 0.0f) targetW = 1920.0f;
    if (targetH <= 0.0f) targetH = 1080.0f;

    UILayout::UpdateCanvasLayouts(&scene, targetW, targetH);

    auto uiToScreen = [&](const glm::vec2& p) -> ImVec2 {
        float normX = p.x / targetW;
        float normY = 1.0f - (p.y / targetH);
        return ImVec2(displayPos.x + normX * displaySize.x, displayPos.y + normY * displaySize.y);
    };

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    for (auto e : selectedEntities)
    {
        if (e != entt::null && reg.valid(e) && reg.any_of<RectTransformComponent>(e))
        {
            const auto& r = reg.get<RectTransformComponent>(e);
            float w = r.computedScreenRect.z - r.computedScreenRect.x;
            float h = r.computedScreenRect.w - r.computedScreenRect.y;
            float hw = w * 0.5f;
            float hh = h * 0.5f;
            glm::vec2 c((r.computedScreenRect.x + r.computedScreenRect.z) * 0.5f,
                        (r.computedScreenRect.y + r.computedScreenRect.w) * 0.5f);

            float rad = glm::radians(r.computedRotation);
            float cosR = std::cos(rad);
            float sinR = std::sin(rad);

            glm::vec2 rel0 = { -hw, -hh };
            glm::vec2 rel1 = {  hw, -hh };
            glm::vec2 rel2 = {  hw,  hh };
            glm::vec2 rel3 = { -hw,  hh };

            glm::vec2 p0 = c + glm::vec2(rel0.x * cosR - rel0.y * sinR, rel0.x * sinR + rel0.y * cosR);
            glm::vec2 p1 = c + glm::vec2(rel1.x * cosR - rel1.y * sinR, rel1.x * sinR + rel1.y * cosR);
            glm::vec2 p2 = c + glm::vec2(rel2.x * cosR - rel2.y * sinR, rel2.x * sinR + rel2.y * cosR);
            glm::vec2 p3 = c + glm::vec2(rel3.x * cosR - rel3.y * sinR, rel3.x * sinR + rel3.y * cosR);

            ImVec2 s0 = uiToScreen(p0);
            ImVec2 s1 = uiToScreen(p1);
            ImVec2 s2 = uiToScreen(p2);
            ImVec2 s3 = uiToScreen(p3);

            ImU32 outlineColor = (e == selectedEntity) ? IM_COL32(50, 150, 255, 230) : IM_COL32(80, 180, 255, 140);
            drawList->AddQuad(s0, s1, s2, s3, outlineColor, 1.5f);

            const float handleSize = 3.5f;
            auto drawHandle = [&](const ImVec2& pt) {
                drawList->AddRectFilled(ImVec2(pt.x - handleSize, pt.y - handleSize),
                                        ImVec2(pt.x + handleSize, pt.y + handleSize),
                                        IM_COL32(255, 255, 255, 240), 1.0f);
                drawList->AddRect(ImVec2(pt.x - handleSize, pt.y - handleSize),
                                  ImVec2(pt.x + handleSize, pt.y + handleSize),
                                  IM_COL32(40, 120, 220, 255), 1.0f);
            };
            drawHandle(s0);
            drawHandle(s1);
            drawHandle(s2);
            drawHandle(s3);
        }
    }

    auto isAncestorSelected = [&](entt::entity candidate) -> bool {
        entt::entity cur = candidate;
        while (cur != entt::null && reg.valid(cur) && scene.HasComponent<SceneTreeComponent>(cur))
        {
            entt::entity parent = scene.GetComponent<SceneTreeComponent>(cur).parent;
            if (parent == entt::null || parent == scene.GetRootEntity()) break;
            if (std::find(selectedEntities.begin(), selectedEntities.end(), parent) != selectedEntities.end())
                return true;
            cur = parent;
        }
        return false;
    };

    bool isMultiSelect = selectedEntities.size() > 1;
    auto& primaryRect = reg.get<RectTransformComponent>(selectedEntity);

    if (!m_WasGizmoUsing)
    {
        glm::vec2 gizmoCenter(0.0f);
        if (isMultiSelect)
        {
            int validCount = 0;
            for (auto e : selectedEntities)
            {
                if (e != entt::null && reg.valid(e) && reg.any_of<RectTransformComponent>(e) && !isAncestorSelected(e))
                {
                    const auto& r = reg.get<RectTransformComponent>(e);
                    gizmoCenter += glm::vec2((r.computedScreenRect.x + r.computedScreenRect.z) * 0.5f,
                                             (r.computedScreenRect.y + r.computedScreenRect.w) * 0.5f);
                    validCount++;
                }
            }
            if (validCount > 0)
                gizmoCenter /= static_cast<float>(validCount);
            else
                gizmoCenter = glm::vec2((primaryRect.computedScreenRect.x + primaryRect.computedScreenRect.z) * 0.5f,
                                        (primaryRect.computedScreenRect.y + primaryRect.computedScreenRect.w) * 0.5f);
        }
        else
        {
            gizmoCenter = glm::vec2((primaryRect.computedScreenRect.x + primaryRect.computedScreenRect.z) * 0.5f,
                                    (primaryRect.computedScreenRect.y + primaryRect.computedScreenRect.w) * 0.5f);
        }

        glm::mat4 T = glm::translate(glm::mat4(1.0f), glm::vec3(gizmoCenter.x, gizmoCenter.y, 0.0f));
        glm::mat4 R = glm::mat4(1.0f);
        if (m_CurrentGizmoMode == ImGuizmo::LOCAL)
            R = glm::rotate(glm::mat4(1.0f), glm::radians(primaryRect.computedRotation), glm::vec3(0.0f, 0.0f, 1.0f));
        glm::mat4 S = glm::scale(glm::mat4(1.0f), glm::vec3(primaryRect.scale.x, primaryRect.scale.y, 1.0f));
        m_ActiveGizmoMatrix = T * R * S;
    }

    ImGuizmo::BeginFrame();
    ImGuizmo::SetOrthographic(true);
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(displayPos.x, displayPos.y, displaySize.x, displaySize.y);

    glm::mat4 view = glm::mat4(1.0f);
    glm::mat4 projection = glm::ortho(0.0f, targetW, 0.0f, targetH, -1000.0f, 1000.0f);

    ImGuizmo::GetStyle().RotationLineThickness = 3.0f;
    ImGuizmo::GetStyle().ScaleLineCircleSize = 5.0f;
    ImGuizmo::GetStyle().ScaleLineThickness = 3.0f;
    ImGuizmo::GetStyle().TranslationLineArrowSize = 5.0f;
    ImGuizmo::GetStyle().TranslationLineThickness = 3.0f;

    bool isCtrlDown = ImGui::GetIO().KeyCtrl || ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl);
    bool useSnap = m_EnableSnap ? !isCtrlDown : isCtrlDown;

    float snapTranslate[3] = { m_snapTranslateUI, m_snapTranslateUI, m_snapTranslateUI };
    float snapScale[3] = { m_snapScale, m_snapScale, m_snapScale };
    float snapRotate[3] = { m_snapRotate, m_snapRotate, m_snapRotate };

    ImGuizmo::OPERATION uiOp = static_cast<ImGuizmo::OPERATION>(0);
    float* snapPtr = nullptr;
    if (m_CurrentGizmoOperation == ImGuizmo::TRANSLATE)
    {
        uiOp = static_cast<ImGuizmo::OPERATION>(ImGuizmo::TRANSLATE_X | ImGuizmo::TRANSLATE_Y);
        if (useSnap) snapPtr = snapTranslate;
    }
    else if (m_CurrentGizmoOperation == ImGuizmo::ROTATE)
    {
        uiOp = ImGuizmo::ROTATE_Z;
        if (useSnap) snapPtr = snapRotate;
    }
    else if (m_CurrentGizmoOperation == ImGuizmo::SCALE)
    {
        uiOp = static_cast<ImGuizmo::OPERATION>(ImGuizmo::SCALE_X | ImGuizmo::SCALE_Y);
        if (useSnap) snapPtr = snapScale;
    }

    glm::mat4 preManipulateMatrix = m_ActiveGizmoMatrix;

    if (uiOp != 0)
    {
        ImGuizmo::Manipulate(
            glm::value_ptr(view), glm::value_ptr(projection),
            uiOp, m_CurrentGizmoMode,
            glm::value_ptr(m_ActiveGizmoMatrix), nullptr,
            snapPtr);
    }

    if (ImGuizmo::IsUsing())
    {
        if (!m_WasGizmoUsing)
        {
            m_InitialTransforms.clear();
            m_InitialRectTransforms.clear();
            m_InitialGizmoMatrix = preManipulateMatrix;
            rv::math::DecomposeToQuat(m_InitialGizmoMatrix, m_InitialGizmoScale, m_InitialGizmoRot, m_InitialGizmoPos);

            for (auto e : selectedEntities)
            {
                if (e != entt::null && reg.valid(e) && reg.any_of<RectTransformComponent>(e))
                {
                    auto& r = reg.get<RectTransformComponent>(e);
                    InitialRectTransform initR;
                    initR.localPos = r.position;
                    initR.size = r.size;
                    initR.rotation = r.rotation;
                    initR.scale = r.scale;
                    initR.screenCenter = glm::vec2((r.computedScreenRect.x + r.computedScreenRect.z) * 0.5f,
                                                   (r.computedScreenRect.y + r.computedScreenRect.w) * 0.5f);
                    if (reg.any_of<UUIDComponent>(e))
                        initR.uuid = reg.get<UUIDComponent>(e).uuid;
                    m_InitialRectTransforms[e] = initR;
                }
            }
            m_WasGizmoUsing = true;
            m_WasUIGizmo = true;
            engine->GetActiveScene().SetDirty(true);
        }

        glm::vec3 curGizmoPos, curGizmoScale;
        glm::quat curGizmoRot;
        rv::math::DecomposeToQuat(m_ActiveGizmoMatrix, curGizmoScale, curGizmoRot, curGizmoPos);

        auto getParentRotation = [&](entt::entity target) -> float {
            if (scene.HasComponent<SceneTreeComponent>(target))
            {
                entt::entity parent = scene.GetComponent<SceneTreeComponent>(target).parent;
                if (parent != entt::null && reg.valid(parent) && parent != scene.GetRootEntity())
                {
                    if (reg.any_of<RectTransformComponent>(parent))
                        return reg.get<RectTransformComponent>(parent).computedRotation;
                }
            }
            return 0.0f;
        };

        if (m_CurrentGizmoOperation == ImGuizmo::TRANSLATE)
        {
            glm::vec2 deltaScreen = glm::vec2(curGizmoPos.x - m_InitialGizmoPos.x, curGizmoPos.y - m_InitialGizmoPos.y);
            if (useSnap && m_snapTranslateUI > 0.001f)
            {
                deltaScreen.x = std::round(deltaScreen.x / m_snapTranslateUI) * m_snapTranslateUI;
                deltaScreen.y = std::round(deltaScreen.y / m_snapTranslateUI) * m_snapTranslateUI;
            }

            for (auto e : selectedEntities)
            {
                if (isAncestorSelected(e)) continue;
                auto it = m_InitialRectTransforms.find(e);
                if (it == m_InitialRectTransforms.end()) continue;

                float parentRot = getParentRotation(e);
                glm::vec2 deltaLocal = (parentRot != 0.0f) ? UILayout::RotatePoint(deltaScreen, glm::vec2(0.0f), -parentRot) : deltaScreen;

                auto& r = reg.get<RectTransformComponent>(e);
                r.position = it->second.localPos + deltaLocal;
            }
        }
        else if (m_CurrentGizmoOperation == ImGuizmo::ROTATE)
        {
            float curAngle = glm::degrees(std::atan2(m_ActiveGizmoMatrix[0][1], m_ActiveGizmoMatrix[0][0]));
            float initAngle = glm::degrees(std::atan2(m_InitialGizmoMatrix[0][1], m_InitialGizmoMatrix[0][0]));
            float deltaAngle = curAngle - initAngle;
            if (useSnap && m_snapRotate > 0.001f)
            {
                deltaAngle = std::round(deltaAngle / m_snapRotate) * m_snapRotate;
            }

            for (auto e : selectedEntities)
            {
                if (isAncestorSelected(e)) continue;
                auto it = m_InitialRectTransforms.find(e);
                if (it == m_InitialRectTransforms.end()) continue;
                const auto& initR = it->second;
                auto& r = reg.get<RectTransformComponent>(e);

                if (!isMultiSelect || m_CurrentGizmoMode == ImGuizmo::LOCAL)
                {
                    r.rotation = initR.rotation + deltaAngle;
                }
                else
                {
                    r.rotation = initR.rotation + deltaAngle;
                    glm::vec2 groupCenter2D(m_InitialGizmoPos.x, m_InitialGizmoPos.y);
                    glm::vec2 newCenter = UILayout::RotatePoint(initR.screenCenter, groupCenter2D, deltaAngle);
                    glm::vec2 deltaScreen = newCenter - initR.screenCenter;

                    float parentRot = getParentRotation(e);
                    glm::vec2 deltaLocal = (parentRot != 0.0f) ? UILayout::RotatePoint(deltaScreen, glm::vec2(0.0f), -parentRot) : deltaScreen;
                    r.position = initR.localPos + deltaLocal;
                }
            }
        }
        else if (m_CurrentGizmoOperation == ImGuizmo::SCALE)
        {
            glm::vec2 scaleFactor(1.0f);
            if (std::abs(m_InitialGizmoScale.x) > 0.0001f) scaleFactor.x = curGizmoScale.x / m_InitialGizmoScale.x;
            if (std::abs(m_InitialGizmoScale.y) > 0.0001f) scaleFactor.y = curGizmoScale.y / m_InitialGizmoScale.y;
            if (useSnap && m_snapScale > 0.001f)
            {
                scaleFactor.x = std::round(scaleFactor.x / m_snapScale) * m_snapScale;
                scaleFactor.y = std::round(scaleFactor.y / m_snapScale) * m_snapScale;
            }

            for (auto e : selectedEntities)
            {
                if (isAncestorSelected(e)) continue;
                auto it = m_InitialRectTransforms.find(e);
                if (it == m_InitialRectTransforms.end()) continue;
                const auto& initR = it->second;
                auto& r = reg.get<RectTransformComponent>(e);

                if (!isMultiSelect || m_CurrentGizmoMode == ImGuizmo::LOCAL)
                {
                    r.scale = initR.scale * scaleFactor;
                    r.scale.x = std::max(0.001f, r.scale.x);
                    r.scale.y = std::max(0.001f, r.scale.y);
                }
                else
                {
                    r.scale = initR.scale * scaleFactor;
                    r.scale.x = std::max(0.001f, r.scale.x);
                    r.scale.y = std::max(0.001f, r.scale.y);

                    glm::vec2 groupCenter2D(m_InitialGizmoPos.x, m_InitialGizmoPos.y);
                    glm::vec2 offset = initR.screenCenter - groupCenter2D;
                    glm::vec2 newCenter = groupCenter2D + offset * scaleFactor;
                    glm::vec2 deltaScreen = newCenter - initR.screenCenter;

                    float parentRot = getParentRotation(e);
                    glm::vec2 deltaLocal = (parentRot != 0.0f) ? UILayout::RotatePoint(deltaScreen, glm::vec2(0.0f), -parentRot) : deltaScreen;
                    r.position = initR.localPos + deltaLocal;
                }
            }
        }

        UILayout::UpdateCanvasLayouts(&scene, targetW, targetH);
        scene.SetDirty(true);
    }
    else
    {
        if (m_WasGizmoUsing && m_WasUIGizmo)
        {
            Scene& activeScene = engine->GetActiveScene();
            auto& currentReg = activeScene.GetRegistry();

            std::vector<EntityRectTransformRecord> beforeRecords;
            std::vector<EntityRectTransformRecord> afterRecords;

            for (const auto& [entityHandle, initR] : m_InitialRectTransforms)
            {
                if (initR.uuid != 0 && currentReg.valid(entityHandle) && currentReg.any_of<RectTransformComponent>(entityHandle))
                {
                    auto& curR = currentReg.get<RectTransformComponent>(entityHandle);
                    bool changed = (curR.position != initR.localPos) ||
                                   (curR.size != initR.size) ||
                                   (curR.rotation != initR.rotation) ||
                                   (curR.scale != initR.scale);
                    if (changed)
                    {
                        beforeRecords.push_back({ initR.uuid, entityHandle, initR.localPos, initR.size, initR.rotation, initR.scale });
                        afterRecords.push_back({ initR.uuid, entityHandle, curR.position, curR.size, curR.rotation, curR.scale });
                    }
                }
            }

            if (!beforeRecords.empty())
            {
                auto cmd = std::make_unique<RectTransformCommand>(&activeScene, beforeRecords, afterRecords);
                CommandHistory::Get().Execute(std::move(cmd));
            }

            activeScene.SetDirty(true);
            UILayout::UpdateCanvasLayouts(&activeScene, targetW, targetH);
        }
        m_WasGizmoUsing = false;
        m_WasUIGizmo = false;
        m_InitialRectTransforms.clear();
    }
}


entt::entity Viewport::ResolveRootEntity(Engine* engine, entt::entity entity) const
{
    if (!m_SelectRootEntity || entity == entt::null)
        return entity;

    auto& scene = engine->GetActiveScene();
    entt::entity current = entity;
    entt::entity rootCandidate = current;

    while (current != entt::null && current != scene.GetRootEntity())
    {
        if (scene.HasComponent<PrefabComponent>(current))
        {
            rootCandidate = current;
            break;
        }

        entt::entity parent = scene.GetParent(current);
        if (parent == entt::null || parent == scene.GetRootEntity())
        {
            rootCandidate = current;
            break;
        }
        current = parent;
        rootCandidate = current;
    }
    return rootCandidate;
}

void Viewport::HandleSelection(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    const SceneState state = engine->GetActiveScene().GetState();
    if (state != SceneState::EDIT && state != SceneState::PAUSE)
    {
        m_SelectionBoxPotential = false;
        m_SelectionBoxActive = false;
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
    {
        m_SelectionBoxPotential = false;
        m_SelectionBoxActive = false;
    }

    ImVec2 mousePos = ImGui::GetIO().MousePos;
    bool isMouseInViewport = mousePos.x >= displayPos.x && mousePos.x <= (displayPos.x + displaySize.x) &&
        mousePos.y >= displayPos.y && mousePos.y <= (displayPos.y + displaySize.y);

    const float gizmoSize = 96.0f;
    const float margin = 10.0f;
    bool isOverOrientationGizmo = mousePos.x >= (displayPos.x + displaySize.x - gizmoSize - margin) &&
        mousePos.x <= (displayPos.x + displaySize.x - margin) &&
        mousePos.y >= (displayPos.y + margin) &&
        mousePos.y <= (displayPos.y + margin + gizmoSize);

    const float leftToolbarWidth = 308.0f;
    const float leftToolbarHeight = 32.0f;
    bool isOverLeftToolbar = mousePos.x >= (displayPos.x + 10.0f) &&
        mousePos.x <= (displayPos.x + 10.0f + leftToolbarWidth) &&
        mousePos.y >= (displayPos.y + 10.0f) &&
        mousePos.y <= (displayPos.y + 10.0f + leftToolbarHeight);

    const float rightToolbarWidth = 206.0f;
    const float rightToolbarHeight = 32.0f;
    float rightToolbarX = displayPos.x + displaySize.x - margin - gizmoSize - 8.0f - rightToolbarWidth;
    bool isOverRightToolbar = mousePos.x >= rightToolbarX &&
        mousePos.x <= (rightToolbarX + rightToolbarWidth) &&
        mousePos.y >= (displayPos.y + margin) &&
        mousePos.y <= (displayPos.y + margin + rightToolbarHeight);

    bool isOverStats = false;
    if (m_ShowStatistics)
    {
        const float statsW = 240.0f;
        const float statsH = 260.0f;
        float statsY = (state == SceneState::EDIT || state == SceneState::PAUSE) ? 115.0f : 14.0f;
        isOverStats = mousePos.x >= (displayPos.x + displaySize.x - statsW - 14.0f) &&
            mousePos.x <= (displayPos.x + displaySize.x - 14.0f) &&
            mousePos.y >= (displayPos.y + statsY) &&
            mousePos.y <= (displayPos.y + statsY + statsH);
    }

    bool isBlockedByUI = isOverOrientationGizmo || isOverLeftToolbar || isOverRightToolbar || isOverStats;
    bool isBlockedByGizmo = m_GizmoDrawnThisFrame && (ImGuizmo::IsUsing() || ImGuizmo::IsOver());

    if (isMouseInViewport && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !isBlockedByGizmo && !isBlockedByUI &&
        !ImGui::IsPopupOpen((const char*)nullptr, ImGuiPopupFlags_AnyPopupId))
    {
        m_SelectionBoxPotential = true;
        m_SelectionBoxActive = false;
        m_SelectionBoxStart = mousePos;
    }

    if (m_SelectionBoxPotential)
    {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            float dragDist = std::hypot(mousePos.x - m_SelectionBoxStart.x, mousePos.y - m_SelectionBoxStart.y);
            if (!m_SelectionBoxActive && dragDist > 6.0f)
            {
                m_SelectionBoxActive = true;
            }

            if (m_SelectionBoxActive)
            {
                ImVec2 boxMin = ImVec2(
                    std::clamp(std::min(m_SelectionBoxStart.x, mousePos.x), displayPos.x, displayPos.x + displaySize.x),
                    std::clamp(std::min(m_SelectionBoxStart.y, mousePos.y), displayPos.y, displayPos.y + displaySize.y)
                );
                ImVec2 boxMax = ImVec2(
                    std::clamp(std::max(m_SelectionBoxStart.x, mousePos.x), displayPos.x, displayPos.x + displaySize.x),
                    std::clamp(std::max(m_SelectionBoxStart.y, mousePos.y), displayPos.y, displayPos.y + displaySize.y)
                );

                ImVec4 acc = GetAccentColor();
                ImU32 fillCol = ImGui::ColorConvertFloat4ToU32(ImVec4(acc.x, acc.y, acc.z, 0.18f));
                ImU32 borderCol = ImGui::ColorConvertFloat4ToU32(ImVec4(acc.x, acc.y, acc.z, 0.85f));

                ImDrawList* drawList = ImGui::GetWindowDrawList();
                drawList->AddRectFilled(boxMin, boxMax, fillCol, 0.0f);
                drawList->AddRect(boxMin, boxMax, borderCol, 0.0f, 0, 1.5f);
            }
        }
        else if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        {
            ImGuiIO& io = ImGui::GetIO();
            bool isMultiModifier = io.KeyCtrl || io.KeyShift;

            auto resolveRootEntity = [&](entt::entity entity) -> entt::entity {
                return ResolveRootEntity(engine, entity);
            };

            if (m_SelectionBoxActive)
            {
                ImVec2 boxMin = ImVec2(
                    std::clamp(std::min(m_SelectionBoxStart.x, mousePos.x), displayPos.x, displayPos.x + displaySize.x),
                    std::clamp(std::min(m_SelectionBoxStart.y, mousePos.y), displayPos.y, displayPos.y + displaySize.y)
                );
                ImVec2 boxMax = ImVec2(
                    std::clamp(std::max(m_SelectionBoxStart.x, mousePos.x), displayPos.x, displayPos.x + displaySize.x),
                    std::clamp(std::max(m_SelectionBoxStart.y, mousePos.y), displayPos.y, displayPos.y + displaySize.y)
                );

                auto& context = engine->GetRenderLayer().GetRenderContext();
                float fboWidth = context.viewportWidth;
                float fboHeight = context.viewportHeight;

                float normMinX = std::clamp((boxMin.x - displayPos.x) / displaySize.x, 0.0f, 1.0f);
                float normMaxX = std::clamp((boxMax.x - displayPos.x) / displaySize.x, 0.0f, 1.0f);
                float normMinY = std::clamp((boxMin.y - displayPos.y) / displaySize.y, 0.0f, 1.0f);
                float normMaxY = std::clamp((boxMax.y - displayPos.y) / displaySize.y, 0.0f, 1.0f);

                uint32_t fboMinX = static_cast<uint32_t>(normMinX * (fboWidth - 1));
                uint32_t fboMaxX = static_cast<uint32_t>(normMaxX * (fboWidth - 1));
                uint32_t fboMinY = static_cast<uint32_t>((1.0f - normMaxY) * (fboHeight - 1));
                uint32_t fboMaxY = static_cast<uint32_t>((1.0f - normMinY) * (fboHeight - 1));

                uint32_t rectW = (fboMaxX >= fboMinX) ? (fboMaxX - fboMinX + 1) : 1;
                uint32_t rectH = (fboMaxY >= fboMinY) ? (fboMaxY - fboMinY + 1) : 1;

                auto pickedIDs = m_SelectionManager ? m_SelectionManager->PickRect(fboMinX, fboMinY, rectW, rectH) : std::vector<uint32_t>{};

                std::unordered_set<entt::entity> resolvedSet;
                auto& scene = engine->GetActiveScene();
                auto& reg = scene.GetRegistry();

                for (uint32_t id : pickedIDs)
                {
                    entt::entity e = static_cast<entt::entity>(id);
                    if (reg.valid(e))
                    {
                        resolvedSet.insert(resolveRootEntity(e));
                    }
                }

                if (auto* cam = m_EditorCamera)
                {
                    glm::mat4 viewProj = cam->GetProjectionMatrix() * cam->GetViewMatrix();
                    auto view = reg.view<TransformComponent>();
                    for (auto e : view)
                    {
                        if (e == scene.GetRootEntity()) continue;
                        auto& tc = view.get<TransformComponent>(e);
                        glm::vec4 clip = viewProj * glm::vec4(tc.GetWorldPosition(), 1.0f);
                        if (clip.w > 0.0001f)
                        {
                            glm::vec3 ndc = glm::vec3(clip) / clip.w;
                            if (ndc.z >= -1.0f && ndc.z <= 1.0f)
                            {
                                float screenX = displayPos.x + (ndc.x * 0.5f + 0.5f) * displaySize.x;
                                float screenY = displayPos.y + ((1.0f - (ndc.y * 0.5f + 0.5f))) * displaySize.y;
                                if (screenX >= boxMin.x && screenX <= boxMax.x && screenY >= boxMin.y && screenY <= boxMax.y)
                                {
                                    resolvedSet.insert(resolveRootEntity(e));
                                }
                            }
                        }
                    }
                }

                std::vector<entt::entity> entitiesList(resolvedSet.begin(), resolvedSet.end());

                if (isMultiModifier)
                {
                    for (auto e : entitiesList)
                        EditorSelection::Get().Add(e);
                }
                else
                {
                    if (entitiesList.empty())
                        EditorSelection::Get().Clear();
                    else
                        EditorSelection::Get().SetSelection(entitiesList, entitiesList.front());
                }
            }
            else
            {
                glm::vec2 mouseViewportPos = { mousePos.x - displayPos.x, mousePos.y - displayPos.y };

                auto& context = engine->GetRenderLayer().GetRenderContext();
                float fboWidth = context.viewportWidth;
                float fboHeight = context.viewportHeight;

                float normX = std::clamp(mouseViewportPos.x / displaySize.x, 0.0f, 1.0f);
                float normY = std::clamp(mouseViewportPos.y / displaySize.y, 0.0f, 1.0f);

                uint32_t fboX = static_cast<uint32_t>(normX * (fboWidth - 1));
                uint32_t fboY = static_cast<uint32_t>((1.0f - normY) * (fboHeight - 1));

                uint32_t pickedID = m_SelectionManager ? m_SelectionManager->Pick(fboX, fboY) : 0;

                if (pickedID != 0)
                {
                    entt::entity entity = static_cast<entt::entity>(pickedID);
                    entity = resolveRootEntity(entity);

                    if (isMultiModifier)
                    {
                        EditorSelection::Get().Toggle(entity);
                    }
                    else
                    {
                        EditorSelection::Get().Select(entity);
                    }
                }
                else
                {
                    if (!isMultiModifier)
                    {
                        EditorSelection::Get().Clear();
                    }
                }
            }

            m_SelectionBoxPotential = false;
            m_SelectionBoxActive = false;
        }
    }
}


