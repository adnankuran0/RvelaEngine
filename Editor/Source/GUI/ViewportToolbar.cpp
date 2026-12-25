#include "editorpch.h"
#include "Scene/Environment.h"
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
#include "Math/RvelaMath.h"
#include "Physics/PhysicsSystem.h"
#include "Physics/PhysicsWorld.h"
#include "Style.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace rv;

void Viewport::DrawPrefabBanner(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    if (!PrefabEditManager::Get().IsInPrefabMode())
        return;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const std::string& prefabName = PrefabEditManager::Get().GetPrefabName();
    
    char bannerText[256];
    snprintf(bannerText, sizeof(bannerText), "Prefab: %s.rprefab", prefabName.c_str());

    const float btnBackW = 75.0f;
    const float btnSaveW = 55.0f;
    const float btnDiscardW = 65.0f;
    const float textW = ImGui::CalcTextSize(bannerText).x;
    const float padding = 12.0f;
    const float bannerW = btnBackW + 8.0f + textW + 16.0f + btnSaveW + 6.0f + btnDiscardW + padding * 2.0f;
    const float bannerH = 32.0f;

    const float bannerX = displayPos.x + std::max(10.0f, (displaySize.x - bannerW) * 0.5f);
    const float bannerY = displayPos.y + 10.0f;

    const ImVec2 rectMin(bannerX, bannerY);
    const ImVec2 rectMax(bannerX + bannerW, bannerY + bannerH);

    drawList->AddRectFilled(rectMin, rectMax, IM_COL32(20, 32, 52, 235), 6.0f);
    drawList->AddRect(rectMin, rectMax, IM_COL32(45, 105, 180, 255), 6.0f, 0, 1.5f);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 0.0f));

    ImGui::SetCursorScreenPos(ImVec2(bannerX + padding, bannerY + 4.0f));

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.35f, 0.55f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.45f, 0.70f, 1.0f));
    if (ImGui::Button("<- Scene", ImVec2(btnBackW, 24.0f)))
    {
        PrefabEditManager::Get().ExitPrefabMode(*engine, true);
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImVec4(0.40f, 0.78f, 1.0f, 1.0f), "%s", bannerText);

    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.28f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.65f, 0.35f, 1.0f));
    if (ImGui::Button("Save", ImVec2(btnSaveW, 24.0f)))
    {
        PrefabEditManager::Get().SaveCurrentPrefab(*engine);
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.22f, 0.22f, 0.8f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.28f, 0.28f, 1.0f));
    if (ImGui::Button("Discard", ImVec2(btnDiscardW, 24.0f)))
    {
        PrefabEditManager::Get().ExitPrefabMode(*engine, false);
    }
    ImGui::PopStyleColor(2);

    ImGui::PopStyleVar(2);
}

void Viewport::DrawToolbar(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const ImVec2 leftToolbarPos = ImVec2(displayPos.x + 10.0f, displayPos.y + 10.0f);
    const ImVec2 leftToolbarSize = ImVec2(308.0f, 32.0f);

    drawList->AddRectFilled(leftToolbarPos, ImVec2(leftToolbarPos.x + leftToolbarSize.x, leftToolbarPos.y + leftToolbarSize.y),
        ImGui::ColorConvertFloat4ToU32(ImVec4(GetThemeTokens().Mantle.x, GetThemeTokens().Mantle.y, GetThemeTokens().Mantle.z, 0.92f)), 6.0f);
    drawList->AddRect(leftToolbarPos, ImVec2(leftToolbarPos.x + leftToolbarSize.x, leftToolbarPos.y + leftToolbarSize.y),
        ImGui::ColorConvertFloat4ToU32(GetThemeTokens().Border), 6.0f, 0, 1.0f);

    const float cubeSize = 96.0f;
    const float margin = 10.0f;
    const ImVec2 rightToolbarSize = ImVec2(206.0f, 32.0f);
    const ImVec2 rightToolbarPos = ImVec2(displayPos.x + displaySize.x - margin - cubeSize - 8.0f - rightToolbarSize.x, displayPos.y + margin);

    drawList->AddRectFilled(rightToolbarPos, ImVec2(rightToolbarPos.x + rightToolbarSize.x, rightToolbarPos.y + rightToolbarSize.y),
        ImGui::ColorConvertFloat4ToU32(ImVec4(GetThemeTokens().Mantle.x, GetThemeTokens().Mantle.y, GetThemeTokens().Mantle.z, 0.92f)), 6.0f);
    drawList->AddRect(rightToolbarPos, ImVec2(rightToolbarPos.x + rightToolbarSize.x, rightToolbarPos.y + rightToolbarSize.y),
        ImGui::ColorConvertFloat4ToU32(GetThemeTokens().Border), 6.0f, 0, 1.0f);

    auto ModeButton = [&](const char* label, bool active, const ImVec2& size = ImVec2(24.0f, 24.0f)) -> bool {
        if (active)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, GetThemeTokens().Accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, GetThemeTokens().AccentHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, GetThemeTokens().AccentActive);
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, GetThemeTokens().Surface1);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, GetThemeTokens().Surface2);
        }

        bool pressed = ImGui::Button(label, size);
        ImGui::PopStyleColor(3);
        return pressed;
    };

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

    ImGui::SetCursorScreenPos(ImVec2(leftToolbarPos.x + 4.0f, leftToolbarPos.y + 4.0f));

    if (ModeButton("P", m_CurrentGizmoOperation == static_cast<ImGuizmo::OPERATION>(-1)))
        SetGizmoOperation(static_cast<ImGuizmo::OPERATION>(-1));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Select (Q)");

    ImGui::SameLine();
    if (ModeButton("T", m_CurrentGizmoOperation == ImGuizmo::TRANSLATE))
        SetGizmoOperation(ImGuizmo::TRANSLATE);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Translate (W)");

    ImGui::SameLine();
    if (ModeButton("R", m_CurrentGizmoOperation == ImGuizmo::ROTATE))
        SetGizmoOperation(ImGuizmo::ROTATE);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rotate (E)");

    ImGui::SameLine();
    if (ModeButton("S", m_CurrentGizmoOperation == ImGuizmo::SCALE))
        SetGizmoOperation(ImGuizmo::SCALE);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Scale (R)");

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    const char* coordLabel = (m_CurrentGizmoMode == ImGuizmo::LOCAL) ? "Local" : "World";
    if (ModeButton(coordLabel, false, ImVec2(48.0f, 24.0f)))
    {
        m_CurrentGizmoMode = (m_CurrentGizmoMode == ImGuizmo::LOCAL) ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
        EditorSettings::Get().UpdateFromViewport(*this);
        EditorSettings::Get().Save();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Transform Space (T)");

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    if (ModeButton("Snap", m_EnableSnap, ImVec2(42.0f, 24.0f)))
    {
        m_EnableSnap = !m_EnableSnap;
        EditorSettings::Get().UpdateFromViewport(*this);
        EditorSettings::Get().Save();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Snapping (Ctrl)\nRight-click for Snap Settings");
    if (ImGui::BeginPopupContextItem("SnapContext"))
    {
        ImGui::OpenPopup("SnapSettingsPopup");
        ImGui::EndPopup();
    }

    ImGui::SameLine(0, 2.0f);
    if (ModeButton("##SnapArrow", false, ImVec2(16.0f, 24.0f)))
        ImGui::OpenPopup("SnapSettingsPopup");
    {
        ImVec2 pMin = ImGui::GetItemRectMin();
        ImVec2 pMax = ImGui::GetItemRectMax();
        ImVec2 center = ImVec2((pMin.x + pMax.x) * 0.5f, (pMin.y + pMax.y) * 0.5f);
        drawList->AddTriangleFilled(
            ImVec2(center.x - 3.5f, center.y - 1.5f),
            ImVec2(center.x + 3.5f, center.y - 1.5f),
            ImVec2(center.x, center.y + 2.5f),
            IM_COL32(180, 185, 195, 240)
        );
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Snap Settings");

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    if (ModeButton("View", false, ImVec2(46.0f, 24.0f)))
        ImGui::OpenPopup("ViewportViewPopup");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Viewport Actions & Selection");

    ImGui::SetCursorScreenPos(ImVec2(rightToolbarPos.x + 4.0f, rightToolbarPos.y + 4.0f));

    DebugBufferMode curDebugMode = engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferMode();
    bool isWireframeActive = engine->GetRenderLayer().GetWireframe();
    const char* bufBtnLabel = "Display";
    float bufBtnWidth = 56.0f;

    if (isWireframeActive && curDebugMode == DebugBufferMode::None)
    {
        bufBtnLabel = "Wireframe";
        bufBtnWidth = 72.0f;
    }
    else
    {
        switch (curDebugMode)
        {
        case DebugBufferMode::Normal: bufBtnLabel = "Normal"; bufBtnWidth = 58.0f; break;
        case DebugBufferMode::Depth: bufBtnLabel = "Depth"; bufBtnWidth = 52.0f; break;
        case DebugBufferMode::Roughness: bufBtnLabel = "Roughness"; bufBtnWidth = 72.0f; break;
        case DebugBufferMode::Metallic: bufBtnLabel = "Metallic"; bufBtnWidth = 62.0f; break;
        case DebugBufferMode::SSAO: bufBtnLabel = "SSAO"; bufBtnWidth = 50.0f; break;
        case DebugBufferMode::SSGI: bufBtnLabel = "SSGI"; bufBtnWidth = 48.0f; break;
        case DebugBufferMode::SSR: bufBtnLabel = "SSR"; bufBtnWidth = 46.0f; break;
        case DebugBufferMode::DirectionalShadow: bufBtnLabel = "Shadow"; bufBtnWidth = 60.0f; break;
        case DebugBufferMode::SpotShadow: bufBtnLabel = "SpotShad"; bufBtnWidth = 66.0f; break;
        case DebugBufferMode::Bloom: bufBtnLabel = "Bloom"; bufBtnWidth = 52.0f; break;
        case DebugBufferMode::BrightPass: bufBtnLabel = "Bright"; bufBtnWidth = 54.0f; break;
        case DebugBufferMode::EntityID: bufBtnLabel = "EntityID"; bufBtnWidth = 62.0f; break;
        case DebugBufferMode::ScreenColor: bufBtnLabel = "Screen"; bufBtnWidth = 56.0f; break;
        case DebugBufferMode::ContactShadows: bufBtnLabel = "ContactShad"; bufBtnWidth = 84.0f; break;
        case DebugBufferMode::PointShadow: bufBtnLabel = "PointShad"; bufBtnWidth = 74.0f; break;
        case DebugBufferMode::MotionBlur: bufBtnLabel = "MotionBlur"; bufBtnWidth = 80.0f; break;
        case DebugBufferMode::LensFlare: bufBtnLabel = "LensFlare"; bufBtnWidth = 74.0f; break;
        case DebugBufferMode::Overdraw: bufBtnLabel = "Overdraw"; bufBtnWidth = 68.0f; break;
        default: break;
        }
    }

    bool isDebugActive = (curDebugMode != DebugBufferMode::None) || isWireframeActive;
    if (ModeButton(bufBtnLabel, isDebugActive, ImVec2(bufBtnWidth, 24.0f)))
        ImGui::OpenPopup("BufferSettingsPopup");

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    if (ModeButton("Overlay", false, ImVec2(66.0f, 24.0f)))
        ImGui::OpenPopup("OverlaysPopup");

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    if (ModeButton("Cam", false, ImVec2(42.0f, 24.0f)))
        ImGui::OpenPopup("CameraSettingsPopup");

    ImGui::PopStyleVar(2);

    if (ImGui::BeginPopup("BufferSettingsPopup"))
    {
        DebugBufferMode curMode = engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferMode();
        bool isWireframe = engine->GetRenderLayer().GetWireframe();

        auto ModeItem = [&](const char* label, DebugBufferMode targetMode) {
            bool isSelected = (curMode == targetMode && !isWireframe);
            if (ImGui::Selectable(label, isSelected))
            {
                engine->GetRenderLayer().GetRenderPipeline().SetDebugBufferMode(targetMode);
                engine->GetRenderLayer().SetWireframe(false);
            }
        };
        
        ImGui::Separator();
        ImGui::Spacing();

        ModeItem("Default", DebugBufferMode::None);
        if (ImGui::Selectable("Wireframe", isWireframe))
        {
            bool newWireframe = !isWireframe;
            engine->GetRenderLayer().SetWireframe(newWireframe);
            if (newWireframe)
            {
                engine->GetRenderLayer().GetRenderPipeline().SetDebugBufferMode(DebugBufferMode::None);
            }
        }
        ImGui::Spacing();

        ImGui::TextDisabled("Geometry Buffers");
        ImGui::Separator();
        ModeItem("Normal", DebugBufferMode::Normal);
        ModeItem("Depth", DebugBufferMode::Depth);
        ModeItem("Roughness", DebugBufferMode::Roughness);
        ModeItem("Metallic", DebugBufferMode::Metallic);
        ModeItem("Overdraw", DebugBufferMode::Overdraw);
        ImGui::Spacing();

        ImGui::TextDisabled("Lighting & Shadows");
        ImGui::Separator();
        ModeItem("Directional Shadow Map", DebugBufferMode::DirectionalShadow);
        if (curMode == DebugBufferMode::DirectionalShadow)
        {
            ImGui::Indent(16.0f);
            int curLayer = engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferLayer();
            ImGui::Text("Cascade:");
            ImGui::SameLine();
            for (int c = 0; c < 4; ++c)
            {
                char cLabel[8];
                snprintf(cLabel, sizeof(cLabel), "%d", c);
                if (c > 0) ImGui::SameLine();
                if (ImGui::RadioButton(cLabel, curLayer == c))
                {
                    engine->GetRenderLayer().GetRenderPipeline().SetDebugBufferLayer(c);
                }
            }
            ImGui::Unindent(16.0f);
        }
        ModeItem("Point Shadow Map", DebugBufferMode::PointShadow);
        if (curMode == DebugBufferMode::PointShadow)
        {
            ImGui::Indent(16.0f);
            int curLayer = engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferLayer();
            ImGui::Text("Light Index:");
            ImGui::SameLine();
            for (int l = 0; l < 4; ++l)
            {
                char lLabel[8];
                snprintf(lLabel, sizeof(lLabel), "%d", l);
                if (l > 0) ImGui::SameLine();
                if (ImGui::RadioButton(lLabel, curLayer == l))
                {
                    engine->GetRenderLayer().GetRenderPipeline().SetDebugBufferLayer(l);
                }
            }

            int curFace = engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferFace();
            ImGui::Text("Face:");
            ImGui::SameLine();
            if (ImGui::RadioButton("All", curFace < 0))
            {
                engine->GetRenderLayer().GetRenderPipeline().SetDebugBufferFace(-1);
            }
            const char* faceNames[] = { "+X", "-X", "+Y", "-Y", "+Z", "-Z" };
            for (int f = 0; f < 6; ++f)
            {
                ImGui::SameLine();
                if (ImGui::RadioButton(faceNames[f], curFace == f))
                {
                    engine->GetRenderLayer().GetRenderPipeline().SetDebugBufferFace(f);
                }
            }
            ImGui::Unindent(16.0f);
        }
        ModeItem("Spot Shadow Map", DebugBufferMode::SpotShadow);
        ImGui::Spacing();

        ImGui::TextDisabled("Screen Space Effects");
        ImGui::Separator();
        ModeItem("SSAO", DebugBufferMode::SSAO);
        ModeItem("Contact Shadows", DebugBufferMode::ContactShadows);
        ModeItem("SSGI", DebugBufferMode::SSGI);
        ModeItem("SSR", DebugBufferMode::SSR);
        ImGui::Spacing();

        ImGui::TextDisabled("Post Processing");
        ImGui::Separator();
        ModeItem("Bloom Buffer", DebugBufferMode::Bloom);
        ModeItem("Bright Pass", DebugBufferMode::BrightPass);
        ModeItem("Motion Blur Buffer", DebugBufferMode::MotionBlur);
        ModeItem("Lens Flare Buffer", DebugBufferMode::LensFlare);
        ModeItem("Screen Color", DebugBufferMode::ScreenColor);
        ModeItem("Entity ID Buffer", DebugBufferMode::EntityID);

        ImGui::EndPopup();
    }

    if (ImGui::BeginPopup("SnapSettingsPopup"))
    {
        bool snapChanged = false;
        ImGui::TextDisabled("Snapping Values");
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::SetNextItemWidth(90);
        if (ImGui::DragFloat("Translate (m)", &m_snapTranslate, 0.05f, 0.01f, 100.0f, "%.2f")) snapChanged = true;

        ImGui::SetNextItemWidth(90);
        if (ImGui::DragFloat("Translate UI (px)", &m_snapTranslateUI, 1.0f, 1.0f, 500.0f, "%.0f")) snapChanged = true;

        ImGui::SetNextItemWidth(90);
        if (ImGui::DragFloat("Rotate (deg)", &m_snapRotate, 1.0f, 0.1f, 180.0f, "%.1f")) snapChanged = true;

        ImGui::SetNextItemWidth(90);
        if (ImGui::DragFloat("Scale", &m_snapScale, 0.05f, 0.01f, 10.0f, "%.2f")) snapChanged = true;

        if (snapChanged)
        {
            EditorSettings::Get().UpdateFromViewport(*this);
            EditorSettings::Get().Save();
        }

        ImGui::EndPopup();
    }

    if (ImGui::BeginPopup("ViewportViewPopup"))
    {
        bool viewChanged = false;
        const bool hasTransformSelection = EditorUtils::HasTransformSelection(*engine);

        ImGui::TextDisabled("View Actions");
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));

        const float btnWidth = 270.0f;
        const float btnHeight = 30.0f;

        auto DrawActionButton = [&](const char* label, const char* shortcut, bool enabled, auto onClick) {
            if (!enabled)
                ImGui::BeginDisabled();

            ImVec2 p0 = ImGui::GetCursorScreenPos();
            if (ImGui::Button(label, ImVec2(btnWidth, btnHeight)))
            {
                onClick();
                ImGui::CloseCurrentPopup();
            }

            ImVec2 textSize = ImGui::CalcTextSize(shortcut);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 shortcutPos = ImVec2(p0.x + btnWidth - textSize.x - 12.0f, p0.y + (btnHeight - textSize.y) * 0.5f);
            dl->AddText(shortcutPos, IM_COL32(160, 165, 175, enabled ? 230 : 110), shortcut);

            if (!enabled)
                ImGui::EndDisabled();
        };

        DrawActionButton("Align Transform with View", "Ctrl+Alt+M", hasTransformSelection, [&]() {
            EditorUtils::AlignSelectedWithView(*engine);
        });
        DrawActionButton("Snap to Floor", "PageDown", hasTransformSelection, [&]() {
            EditorUtils::SnapSelectedToFloor(*engine, false);
        });

        ImGui::PopStyleVar(3);

        ImGui::Spacing();
        ImGui::TextDisabled("Selection");
        ImGui::Separator();
        if (ImGui::Checkbox("Select Root Entity", &m_SelectRootEntity)) viewChanged = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("When clicking an entity in the viewport, automatically select the root entity of the tree.");

        if (viewChanged)
        {
            EditorSettings::Get().UpdateFromViewport(*this);
            EditorSettings::Get().Save();
        }

        ImGui::EndPopup();
    }

    if (ImGui::BeginPopup("OverlaysPopup"))
    {
        bool overlaysChanged = false;

        ImGui::TextDisabled("Visual Overlays");
        ImGui::Separator();
        bool drawGizmos = m_DrawGizmos;
        if (ImGui::Checkbox("Draw Gizmos", &drawGizmos))
        {
            m_DrawGizmos = drawGizmos;
            GizmoPass::s_Enabled = drawGizmos;
            overlaysChanged = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Gizmos (G)");

        auto& debugSettings = DebugRenderer::Get().GetSettings();
        if (ImGui::Checkbox("Infinite Grid", &debugSettings.drawInfiniteGrid)) overlaysChanged = true;
        if (ImGui::Checkbox("Draw Colliders", &debugSettings.drawColliders)) overlaysChanged = true;
        if (ImGui::Checkbox("Draw Bounding Boxes", &debugSettings.drawBoundingBoxes)) overlaysChanged = true;
        if (ImGui::Checkbox("Draw LOD Levels", &debugSettings.drawLODLevels)) overlaysChanged = true;
        if (ImGui::Checkbox("Draw Skeleton", &debugSettings.drawSkeleton)) overlaysChanged = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Draw bones, spring bone chains and body colliders of the selected skeleton");
        if (ImGui::Checkbox("Draw NavMesh", &debugSettings.drawNavMesh)) overlaysChanged = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Draw baked NavMesh surfaces in the viewport");

        ImGui::Spacing();
        ImGui::TextDisabled("Statistics");
        ImGui::Separator();
        if (ImGui::Checkbox("Show Statistics", &m_ShowStatistics)) overlaysChanged = true;

        if (overlaysChanged)
        {
            EditorSettings::Get().UpdateFromViewport(*this);
            EditorSettings::Get().Save();
        }

        ImGui::EndPopup();
    }

    EditorCamera* cam = m_EditorCamera;
    if (cam && ImGui::BeginPopup("CameraSettingsPopup"))
    {
        ImGui::TextDisabled("Camera Settings");
        ImGui::Separator();

        bool camChanged = false;

        bool isCamOrtho = (cam->ProjectionType == Camera::Projection::Orthographic);
        if (ImGui::Checkbox("Orthographic Projection", &isCamOrtho))
        {
            cam->ProjectionType = isCamOrtho ? Camera::Projection::Orthographic : Camera::Projection::Perspective;
            cam->UpdateFrustum();
            camChanged = true;
        }

        if (cam->ProjectionType == Camera::Projection::Perspective)
        {
            ImGui::SetNextItemWidth(120);
            if (ImGui::SliderFloat("FOV", &cam->FOV, 20.0f, 130.0f, "%.0f deg"))
            {
                cam->UpdateFrustum();
                camChanged = true;
            }
        }
        else
        {
            ImGui::SetNextItemWidth(120);
            if (ImGui::DragFloat("Ortho Size", &cam->OrthoSize, 0.2f, 0.1f, 200.0f, "%.1f"))
            {
                cam->UpdateFrustum();
                camChanged = true;
            }
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Movement & Controls");
        ImGui::Separator();

        ImGui::SetNextItemWidth(120);
        if (ImGui::SliderFloat("Speed", &cam->MovementSpeed, 1.0f, 50.0f, "%.1f")) camChanged = true;

        ImGui::SetNextItemWidth(120);
        if (ImGui::SliderFloat("Sprint Speed", &cam->SprintSpeed, 2.0f, 100.0f, "%.1f")) camChanged = true;

        ImGui::SetNextItemWidth(120);
        if (ImGui::SliderFloat("Sensitivity", &cam->MouseSensitivity, 0.01f, 0.5f, "%.3f")) camChanged = true;

        ImGui::SetNextItemWidth(120);
        if (ImGui::SliderFloat("Smoothness", &cam->positionSmoothness, 1.0f, 50.0f, "%.1f")) camChanged = true;

        ImGui::Spacing();
        ImGui::TextDisabled("Clipping Planes");
        ImGui::Separator();

        ImGui::SetNextItemWidth(120);
        if (ImGui::DragFloat("Near Clip", &cam->NearClip, 0.01f, 0.001f, 10.0f, "%.3f"))
        {
            cam->UpdateFrustum();
            camChanged = true;
        }

        ImGui::SetNextItemWidth(120);
        if (ImGui::DragFloat("Far Clip", &cam->FarClip, 10.0f, 10.0f, 50000.0f, "%.0f"))
        {
            cam->UpdateFrustum();
            camChanged = true;
        }

        if (camChanged)
        {
            EditorSettings::Get().UpdateFromCamera(*cam);
            EditorSettings::Get().Save();
        }

        ImGui::EndPopup();
    }
}

void Viewport::DrawOverlayStats(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    bool isCtrlDown = ImGui::GetIO().KeyCtrl || ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl);
    bool isSnappingActive = m_EnableSnap ? !isCtrlDown : isCtrlDown;
    if (isSnappingActive)
    {
        entt::entity selectedEntity = EditorSelection::Get().GetPrimary();
        bool isUI = selectedEntity != entt::null &&
                    engine->GetActiveScene().GetRegistry().valid(selectedEntity) &&
                    engine->GetActiveScene().GetRegistry().any_of<RectTransformComponent>(selectedEntity);

        const char* label = "";
        float val = 0.0f;
        if (m_CurrentGizmoOperation == ImGuizmo::TRANSLATE)
        {
            if (isUI) { label = "Snap: %.0fpx"; val = m_snapTranslateUI; }
            else { label = "Snap: %.2fm"; val = m_snapTranslate; }
        }
        else if (m_CurrentGizmoOperation == ImGuizmo::ROTATE) { label = "Snap: %.1fÂ°"; val = m_snapRotate; }
        else if (m_CurrentGizmoOperation == ImGuizmo::SCALE) { label = "Snap: %.2f";  val = m_snapScale; }

        char buf[64];
        snprintf(buf, sizeof(buf), label, val);
        float snapY = (engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferMode() != DebugBufferMode::None) ? 78.0f : 48.0f;
        ImVec2 textPos = ImVec2(displayPos.x + 12.0f, displayPos.y + snapY);
        ImVec2 snapTextSize = ImGui::CalcTextSize(buf);
        drawList->AddRectFilled(ImVec2(textPos.x - 4, textPos.y - 2), ImVec2(textPos.x + snapTextSize.x + 6, textPos.y + snapTextSize.y + 4), IM_COL32(18, 20, 24, 200), 4.0f);
        drawList->AddText(textPos, IM_COL32(245, 195, 65, 255), buf);
    }

    if (m_ShowStatistics)
    {
        float framerate = ImGui::GetIO().Framerate;
        float frameTimeMs = (framerate > 0.0f) ? (1000.0f / framerate) : 0.0f;

        char fpsBuf[64];
        snprintf(fpsBuf, sizeof(fpsBuf), "%.0f FPS (%.2f ms)", framerate, frameTimeMs);

        ImU32 fpsColor = IM_COL32(90, 220, 120, 255);
        if (framerate < 30.0f)
            fpsColor = IM_COL32(240, 80, 80, 255);
        else if (framerate < 50.0f)
            fpsColor = IM_COL32(245, 200, 65, 255);

        auto& ctx = engine->GetRenderLayer().GetRenderContext();
        uint32_t resW = ctx.viewportWidth > 0 ? ctx.viewportWidth : static_cast<uint32_t>(displaySize.x);
        uint32_t resH = ctx.viewportHeight > 0 ? ctx.viewportHeight : static_cast<uint32_t>(displaySize.y);
        char resBuf[64];
        snprintf(resBuf, sizeof(resBuf), "%u x %u", resW, resH);

        const auto& stats = engine->GetRenderLayer().GetRenderPipeline().GetStats();

        char drawCallBuf[32];
        snprintf(drawCallBuf, sizeof(drawCallBuf), "%u", stats.drawCalls);

        auto FormatStatNum = [](uint32_t val) -> std::string {
            std::string s = std::to_string(val);
            int n = static_cast<int>(s.length()) - 3;
            while (n > 0)
            {
                s.insert(n, ",");
                n -= 3;
            }
            return s;
        };

        std::string triStr = FormatStatNum(stats.triangles);
        std::string vertStr = FormatStatNum(stats.vertices);

        auto& scene = engine->GetActiveScene();
        auto& reg = scene.GetRegistry();
        uint32_t entityCount = static_cast<uint32_t>(reg.storage<entt::entity>().free_list());
        if (entityCount > 0 && reg.valid(scene.GetRootEntity()))
            entityCount--;
        char entBuf[32];
        snprintf(entBuf, sizeof(entBuf), "%u", entityCount);

        uint32_t totalMeshes = stats.meshCount + stats.skeletalMeshCount;
        char meshBuf[64];
        if (stats.skeletalMeshCount > 0)
            snprintf(meshBuf, sizeof(meshBuf), "%u (%u skel)", totalMeshes, stats.skeletalMeshCount);
        else
            snprintf(meshBuf, sizeof(meshBuf), "%u", totalMeshes);

        uint32_t dirLights = ctx.directionalLight.has_value() ? 1 : 0;
        uint32_t pointLights = static_cast<uint32_t>(ctx.pointLights.size());
        uint32_t spotLights = static_cast<uint32_t>(ctx.spotLights.size());
        uint32_t totalLights = dirLights + pointLights + spotLights;
        char lightBuf[64];
        if (totalLights > 0)
            snprintf(lightBuf, sizeof(lightBuf), "%u (%uD/%uP/%uS)", totalLights, dirLights, pointLights, spotLights);
        else
            snprintf(lightBuf, sizeof(lightBuf), "0");

        PhysicsStats physStats = scene.GetPhysicsSystem().GetStats();

        char bodiesBuf[64];
        bool isPlayState = (engine->GetActiveScene().GetState() == SceneState::PLAY);
        if (isPlayState)
        {
            snprintf(bodiesBuf, sizeof(bodiesBuf), "%u (%u act)", 
                physStats.totalBodies + physStats.characterBodies, 
                physStats.activeBodies);
        }
        else
        {
            if (physStats.characterBodies > 0)
            {
                snprintf(bodiesBuf, sizeof(bodiesBuf), "%u (%uD/%uS/%uC)", 
                    physStats.totalBodies + physStats.characterBodies,
                    physStats.dynamicBodies, 
                    physStats.staticBodies,
                    physStats.characterBodies);
            }
            else
            {
                snprintf(bodiesBuf, sizeof(bodiesBuf), "%u (%uD/%uS)", 
                    physStats.totalBodies, 
                    physStats.dynamicBodies, 
                    physStats.staticBodies);
            }
        }

        char collidersBuf[32];
        snprintf(collidersBuf, sizeof(collidersBuf), "%u", physStats.totalColliders);

        char physStepBuf[32];
        snprintf(physStepBuf, sizeof(physStepBuf), "%.2f ms", physStats.stepTimeMs);

        struct StatRow
        {
            const char* label;
            std::string value;
            ImU32 valueColor;
        };

        std::vector<StatRow> rows = {
            { "FPS", fpsBuf, fpsColor },
            { "Resolution", resBuf, IM_COL32(225, 230, 240, 255) },
            { "Draw Calls", drawCallBuf, IM_COL32(225, 230, 240, 255) },
            { "Triangles", triStr, IM_COL32(225, 230, 240, 255) },
            { "Vertices", vertStr, IM_COL32(225, 230, 240, 255) },
            { "Entities", entBuf, IM_COL32(225, 230, 240, 255) },
            { "Meshes", meshBuf, IM_COL32(225, 230, 240, 255) },
            { "Lights", lightBuf, IM_COL32(225, 230, 240, 255) },
            { "Bodies", bodiesBuf, IM_COL32(225, 230, 240, 255) },
            { "Colliders", collidersBuf, IM_COL32(225, 230, 240, 255) }
        };

        if (isPlayState)
        {
            ImU32 stepColor = IM_COL32(90, 220, 120, 255);
            if (physStats.stepTimeMs > 8.0f)
                stepColor = IM_COL32(240, 80, 80, 255);
            else if (physStats.stepTimeMs > 4.0f)
                stepColor = IM_COL32(245, 200, 65, 255);

            rows.push_back({ "Phys Step", physStepBuf, stepColor });
        }

        const float padX = 10.0f;
        const float padY = 8.0f;
        const float rowHeight = 17.0f;
        const float headerHeight = 22.0f;
        const size_t numRows = rows.size();

        float maxLabelW = 0.0f;
        float maxValW = 0.0f;
        for (const auto& r : rows)
        {
            maxLabelW = std::max(maxLabelW, ImGui::CalcTextSize(r.label).x);
            maxValW = std::max(maxValW, ImGui::CalcTextSize(r.value.c_str()).x);
        }

        float panelWidth = std::max(220.0f, maxLabelW + maxValW + padX * 3.0f + 16.0f);
        float panelHeight = headerHeight + padY * 2.0f + static_cast<float>(numRows) * rowHeight;

        bool isEditState = (engine->GetActiveScene().GetState() == SceneState::EDIT);
        float startY = isEditState ? 115.0f : 14.0f;
        ImVec2 panelPos = ImVec2(displayPos.x + displaySize.x - panelWidth - 14.0f, displayPos.y + startY);

        drawList->AddRectFilled(panelPos, ImVec2(panelPos.x + panelWidth, panelPos.y + panelHeight), IM_COL32(18, 20, 24, 215), 5.0f);
        drawList->AddRect(panelPos, ImVec2(panelPos.x + panelWidth, panelPos.y + panelHeight), IM_COL32(50, 54, 62, 200), 5.0f, 0, 1.0f);

        drawList->AddText(ImVec2(panelPos.x + padX, panelPos.y + 6.0f), IM_COL32(245, 195, 65, 255), "STATISTICS");

        float sepY = panelPos.y + headerHeight + 2.0f;
        drawList->AddLine(ImVec2(panelPos.x + 8.0f, sepY), ImVec2(panelPos.x + panelWidth - 8.0f, sepY), IM_COL32(55, 60, 70, 180), 1.0f);

        float curY = sepY + 5.0f;
        for (const auto& r : rows)
        {
            drawList->AddText(ImVec2(panelPos.x + padX, curY), IM_COL32(150, 155, 165, 255), r.label);

            ImVec2 valSize = ImGui::CalcTextSize(r.value.c_str());
            float valX = panelPos.x + panelWidth - padX - valSize.x;
            drawList->AddText(ImVec2(valX, curY), r.valueColor, r.value.c_str());

            curY += rowHeight;
        }
    }
}

void Viewport::DrawDebugBufferBadge(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    DebugBufferMode mode = engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferMode();
    if (mode == DebugBufferMode::None)
        return;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const char* modeName = "";
    switch (mode)
    {
    case DebugBufferMode::Normal: modeName = "Normal"; break;
    case DebugBufferMode::Depth: modeName = "Depth"; break;
    case DebugBufferMode::Roughness: modeName = "Roughness"; break;
    case DebugBufferMode::Metallic: modeName = "Metallic"; break;
    case DebugBufferMode::SSAO: modeName = "SSAO"; break;
    case DebugBufferMode::SSGI: modeName = "SSGI"; break;
    case DebugBufferMode::SSR: modeName = "SSR"; break;
    case DebugBufferMode::DirectionalShadow: modeName = "Directional Shadow Map"; break;
    case DebugBufferMode::SpotShadow: modeName = "Spot Shadow Map"; break;
    case DebugBufferMode::Bloom: modeName = "Bloom"; break;
    case DebugBufferMode::BrightPass: modeName = "Bright Pass"; break;
    case DebugBufferMode::EntityID: modeName = "Entity ID Buffer"; break;
    case DebugBufferMode::ScreenColor: modeName = "Screen Color"; break;
    case DebugBufferMode::ContactShadows: modeName = "Contact Shadows"; break;
    case DebugBufferMode::PointShadow: modeName = "Point Shadow Map"; break;
    case DebugBufferMode::MotionBlur: modeName = "Motion Blur Buffer"; break;
    case DebugBufferMode::LensFlare: modeName = "Lens Flare Buffer"; break;
    default: break;
    }

    bool isEffectDisabled = false;
    const char* disableWarning = nullptr;
    auto& env = engine->GetActiveScene().GetEnvironment();
    if (mode == DebugBufferMode::SSAO && !env.SSAO)
    {
        isEffectDisabled = true;
        disableWarning = " [SSAO is OFF in Environment]";
    }
    else if (mode == DebugBufferMode::MotionBlur && !env.MotionBlur)
    {
        isEffectDisabled = true;
        disableWarning = " [Motion Blur is OFF in Environment]";
    }
    else if (mode == DebugBufferMode::LensFlare && !env.LensFlare)
    {
        isEffectDisabled = true;
        disableWarning = " [Lens Flare is OFF in Environment]";
    }
    else if (mode == DebugBufferMode::ContactShadows && !env.ContactShadows)
    {
        isEffectDisabled = true;
        disableWarning = " [Contact Shadows is OFF in Environment]";
    }
    else if (mode == DebugBufferMode::SSGI && !env.SSGI)
    {
        isEffectDisabled = true;
        disableWarning = " [SSGI is OFF in Environment]";
    }

    char titleBuf[160];
    if (isEffectDisabled && disableWarning)
        snprintf(titleBuf, sizeof(titleBuf), "Debug View: %s%s", modeName, disableWarning);
    else if (mode == DebugBufferMode::DirectionalShadow)
        snprintf(titleBuf, sizeof(titleBuf), "Debug View: %s (Cascade %d)", modeName, engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferLayer());
    else if (mode == DebugBufferMode::PointShadow)
    {
        int curFace = engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferFace();
        const char* faceNames[] = { "+X", "-X", "+Y", "-Y", "+Z", "-Z" };
        if (curFace >= 0 && curFace < 6)
            snprintf(titleBuf, sizeof(titleBuf), "Debug View: %s (Light %d, Face %s)", modeName, engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferLayer(), faceNames[curFace]);
        else
            snprintf(titleBuf, sizeof(titleBuf), "Debug View: %s (Light %d, All Faces)", modeName, engine->GetRenderLayer().GetRenderPipeline().GetDebugBufferLayer());
    }
    else
        snprintf(titleBuf, sizeof(titleBuf), "Debug View: %s", modeName);

    ImVec2 badgePos = ImVec2(displayPos.x + 12.0f, displayPos.y + 48.0f);
    ImVec2 textSize = ImGui::CalcTextSize(titleBuf);
    float badgeW = textSize.x + 64.0f;
    float badgeH = 26.0f;

    ImU32 bgCol = isEffectDisabled ? IM_COL32(55, 25, 20, 230) : IM_COL32(20, 32, 50, 230);
    ImU32 borderCol = isEffectDisabled ? IM_COL32(230, 80, 50, 255) : IM_COL32(50, 140, 230, 255);

    drawList->AddRectFilled(badgePos, ImVec2(badgePos.x + badgeW, badgePos.y + badgeH), bgCol, 5.0f);
    drawList->AddRect(badgePos, ImVec2(badgePos.x + badgeW, badgePos.y + badgeH), borderCol, 5.0f, 0, 1.5f);

    ImVec2 textPos = ImVec2(badgePos.x + 8.0f, badgePos.y + (badgeH - textSize.y) * 0.5f);
    ImU32 textCol = isEffectDisabled ? IM_COL32(255, 130, 100, 255) : IM_COL32(110, 200, 255, 255);
    drawList->AddText(textPos, textCol, titleBuf);

    ImGui::SetCursorScreenPos(ImVec2(badgePos.x + badgeW - 52.0f, badgePos.y + 2.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.12f, 0.12f, 0.8f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.65f, 0.2f, 0.2f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.85f, 0.25f, 0.25f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    if (ImGui::Button("Reset##DebugReset", ImVec2(48.0f, 22.0f)))
    {
        engine->GetRenderLayer().GetRenderPipeline().SetDebugBufferMode(DebugBufferMode::None);
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
}

void Viewport::DrawOrientationGizmo(Engine* engine, ImVec2& displayPos, ImVec2& displaySize)
{
    EditorCamera* cam = m_EditorCamera;
    if (!cam) return;

    const float gizmoSize = 96.0f;
    const float margin = 10.0f;
    ImVec2 gizmoPos = ImVec2(displayPos.x + displaySize.x - gizmoSize - margin, displayPos.y + margin);

    glm::mat4 viewMatrix = cam->GetViewMatrix();

    ImGuizmo::SetDrawlist();
    ImGuizmo::ViewManipulate(
        glm::value_ptr(viewMatrix),
        5.0f,
        gizmoPos,
        ImVec2(gizmoSize, gizmoSize),
        IM_COL32(24, 26, 30, 210)
    );

    glm::mat4 invView = glm::inverse(viewMatrix);
    glm::vec3 newForward = -glm::vec3(invView[2]);

    if (glm::length(newForward) > 0.001f && glm::dot(cam->Front, newForward) < 0.9999f)
    {
        glm::vec3 focusPoint = cam->Position + cam->Front * 5.0f;
        cam->SetDirection(newForward, &focusPoint);
    }
}



