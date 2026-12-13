#include "editorpch.h"
#include "InspectorUIUtils.h"
#include "GUI/EditorUI.h"
#include "GUI/Style.h"

namespace rv::UI {

bool BeginPropertyTable(const char* id, float labelRatio)
{
	if (ImGui::BeginTable(id, 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody | ImGuiTableFlags_NoSavedSettings))
	{
		ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthStretch, labelRatio);
		ImGui::TableSetupColumn("Widget", ImGuiTableColumnFlags_WidthStretch, 1.0f - labelRatio);
		return true;
	}
	return false;
}

void EndPropertyTable()
{
	ImGui::EndTable();
}

void PropertyLabel(const char* label)
{
	ImGui::TableNextRow(ImGuiTableRowFlags_None, 24.0f);
	ImGui::TableSetColumnIndex(0);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	ImGui::TableSetColumnIndex(1);
	ImGui::SetNextItemWidth(-FLT_MIN);
}

bool DrawTransformRow(const char* label, glm::vec3& values, float resetValue, float speed, float min, float max, bool isScale, bool* lockRatio)
{
	const ThemeTokens& tokens = GetThemeTokens();
	ImGui::TableNextRow(ImGuiTableRowFlags_None, 26.0f);
	ImGui::TableSetColumnIndex(0);
	ImGui::AlignTextToFramePadding();

	ImGui::PushID(label);

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.AccentSubtle);
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.AccentActive);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
	float btnH = ImGui::GetFrameHeight();
	bool changed = false;

	if (ImGui::Button("R", ImVec2(btnH, btnH)))
	{
		values = glm::vec3(resetValue);
		changed = true;
	}
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("Reset %s to (%.2f, %.2f, %.2f)", label, resetValue, resetValue, resetValue);
	}
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(3);

	ImGui::SameLine(0, 4.0f);
	ImGui::TextUnformatted(label);

	if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
	{
		ImGui::OpenPopup("RowContextMenu");
	}

	if (isScale && lockRatio)
	{
		float availCol0 = ImGui::GetContentRegionAvail().x;
		float lockSize = btnH;
		if (availCol0 > lockSize + 4.0f)
			ImGui::SameLine(ImGui::GetCursorPosX() + availCol0 - lockSize);
		else
			ImGui::SameLine(0, 6.0f);

		bool locked = *lockRatio;
		ImTextureID lockTex = (ImTextureID)(intptr_t)IconLibrary::Get().GetIcon(locked ? EditorIcon::LockClosed : EditorIcon::LockOpen).GetID();

		ImVec4 lockBtnCol = locked ? tokens.AccentSubtle : ImVec4(0, 0, 0, 0);
		ImVec4 lockBtnHov = locked ? tokens.Accent : tokens.Surface1;
		ImGui::PushStyleColor(ImGuiCol_Button, lockBtnCol);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, lockBtnHov);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.AccentActive);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f, 3.0f));

		const ImVec2 iconSize(lockSize - 6.0f, lockSize - 6.0f);
		const ImVec4 tintCol = locked ? tokens.Text : tokens.TextMuted;

		if (ImGui::ImageButton("##lockRatioBtn", lockTex, iconSize, ImVec2(0, 0), ImVec2(1, 1), ImVec4(0, 0, 0, 0), tintCol))
		{
			*lockRatio = !locked;
		}
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(3);

		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip(locked ? "Scale proportions locked (Uniform scaling)\nClick to unlock"
									 : "Scale proportions unlocked\nClick to lock proportions");
		}
	}

	auto& clipboard = InspectorContext::GetTransformClipboard();

	if (ImGui::BeginPopup("RowContextMenu"))
	{
		if (ImGui::MenuItem(("Reset " + std::string(label)).c_str()))
		{
			values = glm::vec3(resetValue);
			changed = true;
		}
		ImGui::Separator();
		if (ImGui::MenuItem(("Copy " + std::string(label)).c_str()))
		{
			clipboard.vec3Value = values;
			clipboard.hasVec3 = true;
		}
		if (ImGui::MenuItem(("Paste " + std::string(label)).c_str(), nullptr, false, clipboard.hasVec3))
		{
			values = clipboard.vec3Value;
			changed = true;
		}
		if (isScale && lockRatio)
		{
			ImGui::Separator();
			ImGui::MenuItem("Lock Scale Proportions", nullptr, lockRatio);
		}
		ImGui::EndPopup();
	}

	ImGui::TableSetColumnIndex(1);

	ImGuiStyle& style = ImGui::GetStyle();
	float buttonWidth = ImGui::GetFrameHeight();
	float totalWidth = ImGui::GetContentRegionAvail().x;
	float itemSpacing = style.ItemSpacing.x;
	float inputWidth = std::max((totalWidth - (buttonWidth * 3.0f) - (itemSpacing * 5.0f)) / 3.0f, 1.0f);

	glm::vec3 oldVals = values;
	bool chX = DrawAxisControl("X", values.x, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisX, tokens.AxisXHover, tokens.AxisXActive);
	if (chX && isScale && lockRatio && *lockRatio && values.x == resetValue && oldVals.x != resetValue)
		values = glm::vec3(resetValue);

	ImGui::SameLine(0, itemSpacing);
	bool chY = DrawAxisControl("Y", values.y, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisY, tokens.AxisYHover, tokens.AxisYActive);
	if (chY && isScale && lockRatio && *lockRatio && values.y == resetValue && oldVals.y != resetValue)
		values = glm::vec3(resetValue);

	ImGui::SameLine(0, itemSpacing);
	bool chZ = DrawAxisControl("Z", values.z, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisZ, tokens.AxisZHover, tokens.AxisZActive);
	if (chZ && isScale && lockRatio && *lockRatio && values.z == resetValue && oldVals.z != resetValue)
		values = glm::vec3(resetValue);

	if (isScale && lockRatio && *lockRatio)
	{
		if (chX)
		{
			float ratio = (oldVals.x != 0.0f) ? (values.x / oldVals.x) : 1.0f;
			if (std::abs(oldVals.x) < 0.0001f)
			{
				values.y = values.x;
				values.z = values.x;
			}
			else
			{
				values.y = std::clamp(oldVals.y * ratio, min, max);
				values.z = std::clamp(oldVals.z * ratio, min, max);
			}
		}
		else if (chY)
		{
			float ratio = (oldVals.y != 0.0f) ? (values.y / oldVals.y) : 1.0f;
			if (std::abs(oldVals.y) < 0.0001f)
			{
				values.x = values.y;
				values.z = values.y;
			}
			else
			{
				values.x = std::clamp(oldVals.x * ratio, min, max);
				values.z = std::clamp(oldVals.z * ratio, min, max);
			}
		}
		else if (chZ)
		{
			float ratio = (oldVals.z != 0.0f) ? (values.z / oldVals.z) : 1.0f;
			if (std::abs(oldVals.z) < 0.0001f)
			{
				values.x = values.z;
				values.y = values.z;
			}
			else
			{
				values.x = std::clamp(oldVals.x * ratio, min, max);
				values.y = std::clamp(oldVals.y * ratio, min, max);
			}
		}
	}

	ImGui::PopID();
	return changed || chX || chY || chZ || (values != oldVals);
}

void DrawVec3Control(const char* label, glm::vec3& values, float resetValue, float speed, float min, float max)
{
	DrawVec3Row(label, values, resetValue, speed, min, max);
}

void DrawVec2Control(const char* label, glm::vec2& values, float resetValue, float speed, float min, float max)
{
	DrawVec2Row(label, values, resetValue, speed, min, max);
}

} // namespace rv::UI
