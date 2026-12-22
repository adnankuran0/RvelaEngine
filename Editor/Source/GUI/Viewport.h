#pragma once
#include "entt/entt.h"
#include "glm/glm.hpp"
#include "ImGui/imgui.h"
#include "ImGui/ImGuizmo.h"

#include <vector>
#include <unordered_map>
#include <optional>
#include "glm/gtc/quaternion.hpp"
#include "Scene/EntityUUID.h"
#include "Panels/EditorPanel.h"

namespace rv {

class Engine;
class EditorCamera;
class SelectionManager;

class Viewport : public EditorPanel
{
public:
	Viewport() : EditorPanel("Viewport", true) {}
public:
	void Draw(Engine* engine, bool orbitDragActive = false, entt::entity terrainBrushTarget = entt::null);
	void SetEditorCamera(EditorCamera* camera) noexcept { m_EditorCamera = camera; }
	void SetSelectionManager(SelectionManager* selectionManager) noexcept { m_SelectionManager = selectionManager; }

	bool ContainsPoint(const glm::vec2& point) const;
	void OpenContextMenu(const ImVec2& mousePos) { m_PendingContextMenu = true; m_ContextMenuMousePos = mousePos; }

	float GetSnapTranslate() const { return m_snapTranslate; }
	void SetSnapTranslate(float v) { m_snapTranslate = v; }
	float GetSnapTranslateUI() const { return m_snapTranslateUI; }
	void SetSnapTranslateUI(float v) { m_snapTranslateUI = v; }
	float GetSnapRotate() const { return m_snapRotate; }
	void SetSnapRotate(float v) { m_snapRotate = v; }
	float GetSnapScale() const { return m_snapScale; }
	void SetSnapScale(float v) { m_snapScale = v; }
	bool GetEnableSnap() const { return m_EnableSnap; }
	void SetEnableSnap(bool v) { m_EnableSnap = v; }
	ImGuizmo::MODE GetGizmoMode() const { return m_CurrentGizmoMode; }
	void SetGizmoMode(ImGuizmo::MODE m) { m_CurrentGizmoMode = m; }
	bool GetSelectRootEntity() const { return m_SelectRootEntity; }
	void SetSelectRootEntity(bool v) { m_SelectRootEntity = v; }
	bool GetDrawGizmos() const { return m_DrawGizmos; }
	void SetDrawGizmos(bool v) { m_DrawGizmos = v; }
	bool GetShowStatistics() const { return m_ShowStatistics; }
	void SetShowStatistics(bool v) { m_ShowStatistics = v; }

private:
	void SetGizmoOperation(ImGuizmo::OPERATION operation);
	void DrawGizmos(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void DrawUIGizmos(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void DrawToolbar(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void DrawPrefabBanner(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void DrawOverlayStats(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void DrawOrientationGizmo(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void DrawDebugBufferBadge(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void HandleSelection(Engine* engine, ImVec2& displayPos, ImVec2& displaySize);
	void DrawContextMenu(Engine* engine, const ImVec2& displayPos, const ImVec2& displaySize);
	glm::vec3 CalculateSpawnPosition(Engine* engine, const ImVec2& mousePos, const ImVec2& displayPos, const ImVec2& displaySize);
	entt::entity ResolveRootEntity(Engine* engine, entt::entity entity) const;

private:
	float m_snapTranslate = 1.0f;
	float m_snapTranslateUI = 10.0f;
	float m_snapRotate = 15.0f;
	float m_snapScale = 0.5f;
	bool m_EnableSnap = false;
	bool m_SelectRootEntity = true;
	bool m_DrawGizmos = true;
	bool m_ShowStatistics = true;

	ImGuizmo::OPERATION m_CurrentGizmoOperation = ImGuizmo::TRANSLATE;
	ImGuizmo::MODE m_CurrentGizmoMode = ImGuizmo::WORLD;

	struct InitialTransform {
		glm::mat4 worldMatrix{ 1.0f };
		glm::vec3 worldPos{ 0.0f };
		glm::quat worldRot{ 1.0f, 0.0f, 0.0f, 0.0f };
		glm::vec3 worldScale{ 1.0f };
		glm::vec3 localPos{ 0.0f };
		glm::quat localRot{ 1.0f, 0.0f, 0.0f, 0.0f };
		glm::vec3 localScale{ 1.0f };
		EntityUUID uuid{ 0 };
	};

	struct InitialRectTransform {
		glm::vec2 localPos{ 0.0f };
		glm::vec2 size{ 100.0f };
		float rotation = 0.0f;
		glm::vec2 scale{ 1.0f };
		glm::vec2 screenCenter{ 0.0f };
		EntityUUID uuid{ 0 };
	};

	bool m_WasGizmoUsing = false;
	bool m_WasUIGizmo = false;
	ImVec2 m_PanelPosition{ 0.0f, 0.0f };
	ImVec2 m_PanelSize{ 0.0f, 0.0f };
	std::unordered_map<entt::entity, InitialTransform> m_InitialTransforms;
	std::unordered_map<entt::entity, InitialRectTransform> m_InitialRectTransforms;
	glm::mat4 m_ActiveGizmoMatrix{ 1.0f };
	glm::mat4 m_InitialGizmoMatrix{ 1.0f };
	glm::vec3 m_InitialGizmoPos{ 0.0f };
	glm::quat m_InitialGizmoRot{ 1.0f, 0.0f, 0.0f, 0.0f };
	glm::vec3 m_InitialGizmoScale{ 1.0f };
	bool m_SelectionBoxPotential = false;
	bool m_SelectionBoxActive = false;
	ImVec2 m_SelectionBoxStart{ 0.0f, 0.0f };

	bool m_PendingContextMenu = false;
	bool m_GizmoDrawnThisFrame = false;
	ImVec2 m_ContextMenuMousePos{ 0.0f, 0.0f };
	glm::vec3 m_ContextSpawnPos{ 0.0f };
	std::optional<glm::vec3> m_ContextSpawnNormal;

	EditorCamera* m_EditorCamera = nullptr;
	SelectionManager* m_SelectionManager = nullptr;
};

}
