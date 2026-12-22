#include "editorpch.h"
#include "InspectorPanel.h"
#include "Inspector/InspectorContext.h"
#include "Inspector/InspectorHeader.h"
#include "Inspector/InspectorUIUtils.h"
#include "Inspector/TransformInspectors.h"
#include "Inspector/MeshInspectors.h"
#include "Inspector/LightInspectors.h"
#include "Inspector/PhysicsInspectors.h"
#include "Inspector/MaterialInspectors.h"
#include "Inspector/ScriptInspectors.h"
#include "Inspector/MediaInspectors.h"
#include "Inspector/UIInspectors.h"
#include "Inspector/NavigationInspectors.h"
#include "Inspector/TerrainInspectors.h"
#include "Inspector/AddComponentPopup.h"

#include "Core/Engine.h"
#include "EditorSelection.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Components/TransformComponent.h"
#include "Commands/CommandHistory.h"
#include "GUI/EditorUI.h"
#include "GUI/Style.h"
#include "Render/IconLibrary.h"
#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include <algorithm>
#include <vector>

namespace rv {

void InspectorPanel::DrawMultiSelection(Scene& scene)
{
	entt::registry& registry = scene.GetRegistry();
	const auto& selected = EditorSelection::Get().GetSelectedEntities();
	const ThemeTokens& tokens = GetThemeTokens();

	std::vector<entt::entity> validEntities;
	validEntities.reserve(selected.size());
	for (auto e : selected)
	{
		if (e != entt::null && registry.valid(e))
			validEntities.push_back(e);
	}

	if (validEntities.empty())
		return;

	bool allActive = true;
	for (auto e : validEntities)
	{
		if (!scene.IsEntitySelfActive(e))
		{
			allActive = false;
			break;
		}
	}

	if (ImGui::Checkbox("##MultiEntityActive", &allActive))
	{
		for (auto e : validEntities)
			scene.SetEntityActive(e, allActive);
		scene.SetDirty(true);
	}
	ImGui::SameLine();

	PushFont(EditorFont::Heading);
	ImGui::Text("%zu Entities Selected", validEntities.size());
	PopFont();

	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();

	std::vector<entt::entity> transformEntities;
	for (auto e : validEntities)
	{
		if (registry.any_of<TransformComponent>(e))
			transformEntities.push_back(e);
	}

	if (!transformEntities.empty())
	{
		if (UI::DrawSectionHeader("Transform (Multi-Edit)", true))
		{
			auto& firstTc = registry.get<TransformComponent>(transformEntities[0]);
			glm::vec3 pos = firstTc.GetPosition();
			glm::vec3 rot = firstTc.GetEulerRotation();
			glm::vec3 scl = firstTc.GetScale();

			glm::vec3 oldPos = pos;
			glm::vec3 oldRot = rot;
			glm::vec3 oldScl = scl;

			if (UI::BeginPropertyTable("MultiTransformTable", 0.35f))
			{
				bool chPos = UI::DrawTransformRow("Position", pos, 0.0f, 0.1f, -FLT_MAX, FLT_MAX);
				bool chRot = UI::DrawTransformRow("Rotation", rot, 0.0f, 0.5f, -FLT_MAX, FLT_MAX);
				bool chScl = UI::DrawTransformRow("Scale", scl, 1.0f, 0.05f, 0.001f, 1000.0f);

				if (chPos)
				{
					glm::vec3 delta = pos - oldPos;
					for (auto e : transformEntities)
					{
						auto& tc = registry.get<TransformComponent>(e);
						tc.SetPosition(tc.GetPosition() + delta);
						tc.SetDirty();
					}
					scene.SetDirty(true);
				}
				if (chRot)
				{
					glm::vec3 delta = rot - oldRot;
					for (auto e : transformEntities)
					{
						auto& tc = registry.get<TransformComponent>(e);
						tc.SetEulerRotation(tc.GetEulerRotation() + delta);
						tc.SetDirty();
					}
					scene.SetDirty(true);
				}
				if (chScl)
				{
					glm::vec3 delta = scl - oldScl;
					for (auto e : transformEntities)
					{
						auto& tc = registry.get<TransformComponent>(e);
						tc.SetScale(tc.GetScale() + delta);
						tc.SetDirty();
					}
					scene.SetDirty(true);
				}

				UI::EndPropertyTable();
			}
			ImGui::TreePop();
		}
	}
	else
	{
		ImGui::TextColored(tokens.TextMuted, "No shared Transform component across selected entities.");
	}
}

void InspectorPanel::Draw(Engine* engine, TerrainPanel& terrainPanel)
{
	if (!m_IsOpen)
		return;

	Scene& scene = engine->GetActiveScene();
	entt::registry& registry = scene.GetRegistry();
	const ThemeTokens& tokens = GetThemeTokens();

	if (m_Locked && (m_LockedEntity == entt::null || !registry.valid(m_LockedEntity)))
	{
		m_Locked = false;
		m_LockedEntity = entt::null;
	}

	entt::entity selectedEntity = m_Locked ? m_LockedEntity : EditorSelection::Get().GetPrimary();
	const size_t selectionCount = m_Locked ? 1 : EditorSelection::Get().GetCount();

	InspectorContext::SetScene(&scene);
	InspectorContext::SetCurrentEntity(selectedEntity);

	ImGui::Begin("Inspector", nullptr, ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoCollapse);

	if (selectedEntity == entt::null || !registry.valid(selectedEntity))
	{
		ImVec2 size = ImGui::GetContentRegionAvail();
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (size.y * 0.4f));
		const char* msg = "Select an entity to inspect";
		float textWidth = ImGui::CalcTextSize(msg).x;
		ImGui::SetCursorPosX((size.x - textWidth) * 0.5f);
		ImGui::TextDisabled("%s", msg);
		ImGui::End();
		return;
	}

	if (selectionCount > 1)
	{
		DrawMultiSelection(scene);
		ImGui::End();
		return;
	}

	// Top utility bar: Component filter + Pin/Lock toggle
	float btnH = ImGui::GetFrameHeight();
	float availW = ImGui::GetContentRegionAvail().x;
	float filterW = std::max(availW - btnH - 6.0f, 60.0f);
	UI::DrawSearchInput("##InspectorFilter", m_ComponentFilter, sizeof(m_ComponentFilter), "Filter components...", filterW);
	InspectorContext::SetComponentFilter(m_ComponentFilter);

	ImGui::SameLine(0.0f, 6.0f);
	ImTextureID lockTex = (ImTextureID)(intptr_t)IconLibrary::Get().GetIcon(m_Locked ? EditorIcon::LockClosed : EditorIcon::LockOpen).GetID();
	ImGui::PushStyleColor(ImGuiCol_Button, m_Locked ? tokens.AccentSubtle : tokens.Surface0);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, m_Locked ? tokens.Accent : tokens.Surface1);
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.AccentActive);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f, 3.0f));
	if (ImGui::ImageButton("##LockInspector", lockTex, ImVec2(btnH - 6.0f, btnH - 6.0f), ImVec2(0, 0), ImVec2(1, 1), ImVec4(0, 0, 0, 0), m_Locked ? tokens.Accent : tokens.TextMuted))
	{
		m_Locked = !m_Locked;
		m_LockedEntity = m_Locked ? selectedEntity : entt::null;
	}
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip(m_Locked ? "Inspector Locked (click to unlock)" : "Lock Inspector to current entity");
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(3);

	ImGui::Spacing();

	if (!InspectorHeader::Draw(scene, selectedEntity))
	{
		InspectorContext::SetComponentFilter("");
		ImGui::End();
		return;
	}

	TransformInspectors::DrawTransform(scene, selectedEntity);
	MeshInspectors::Draw(scene, selectedEntity);
	LightInspectors::Draw(scene, selectedEntity);
	PhysicsInspectors::Draw(scene, selectedEntity);
	MaterialInspectors::Draw(scene, selectedEntity);
	TransformInspectors::DrawHierarchy(scene, selectedEntity);
	MediaInspectors::Draw(scene, selectedEntity);
	UIInspectors::Draw(scene, selectedEntity);
	NavigationInspectors::Draw(scene, selectedEntity);
	TerrainInspectors::Draw(scene, selectedEntity, terrainPanel);
	ScriptInspectors::Draw(scene, selectedEntity);

	InspectorContext::SetComponentFilter("");

	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();

	AddComponentPopup::Draw(scene, selectedEntity);

	if ((ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows)) && GImGui && GImGui->ActiveIdHasBeenEditedThisFrame)
	{
		scene.SetDirty(true);
	}

	static entt::entity s_TrackingEntity = entt::null;
	static ImGuiID s_LastActiveId = 0;
	static json s_BeforeSnapshot;

	ImGuiWindow* inspectorWindow = ImGui::GetCurrentWindow();
	ImGuiID activeId = GImGui ? GImGui->ActiveId : 0;
	ImGuiWindow* activeWindow = GImGui ? GImGui->ActiveIdWindow : nullptr;

	bool activeInInspector = (activeWindow && inspectorWindow && (activeWindow == inspectorWindow || activeWindow->RootWindow == inspectorWindow->RootWindow));

	if (s_LastActiveId != 0 && (activeId != s_LastActiveId || !activeInInspector))
	{
		if (s_TrackingEntity != entt::null && registry.valid(s_TrackingEntity))
		{
			json afterSnapshot = SceneSerializer::SerializeEntity(scene, s_TrackingEntity, false);
			if (!s_BeforeSnapshot.is_null() && !s_BeforeSnapshot.empty() && s_BeforeSnapshot != afterSnapshot)
			{
				auto cmd = std::make_unique<EntitySnapshotCommand>(&scene, s_TrackingEntity, s_BeforeSnapshot, afterSnapshot, "Edit Property");
				CommandHistory::Get().Execute(std::move(cmd));
			}
		}
		s_LastActiveId = 0;
		s_TrackingEntity = entt::null;
		s_BeforeSnapshot.clear();
	}

	if (activeId != 0 && activeInInspector && s_LastActiveId == 0)
	{
		s_TrackingEntity = selectedEntity;
		s_LastActiveId = activeId;
		if (s_TrackingEntity != entt::null && registry.valid(s_TrackingEntity))
		{
			s_BeforeSnapshot = SceneSerializer::SerializeEntity(scene, s_TrackingEntity, false);
		}
	}

	ImGui::End();
}

} // namespace rv
