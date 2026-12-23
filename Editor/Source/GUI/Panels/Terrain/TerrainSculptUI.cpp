#include "editorpch.h"
#include "TerrainSculptUI.h"
#include "TerrainBrushController.h"
#include "GUI/Panels/Inspector/InspectorUIUtils.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include <algorithm>
#include <cmath>

namespace rv {

void TerrainSculptUI::DrawTab(TerrainAsset& asset)
{
    const char* toolLabels[] = { "Raise / Lower", "Smooth", "Flatten", "Ramp", "Noise", "Hole" };
    const float available = ImGui::GetContentRegionAvail().x;
    auto& tool = TerrainBrush::GetToolState().sculptTool;
    if (available < 200.0f)
    {
        int index = static_cast<int>(tool);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::Combo("##SculptTool", &index, toolLabels, IM_ARRAYSIZE(toolLabels)))
            tool = static_cast<TerrainSculptTool>(index);
    }
    else
    {
        const int columns = available >= 290.0f ? 3 : 2;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float buttonWidth = (available - spacing * (columns - 1)) / columns;
        for (int i = 0; i < IM_ARRAYSIZE(toolLabels); ++i)
        {
            if (i % columns != 0)
                ImGui::SameLine();

            const bool selected = static_cast<int>(tool) == i;
            if (selected)
                ImGui::PushStyleColor(ImGuiCol_Button, GetAccentColor());
            if (ImGui::Button(toolLabels[i], ImVec2(buttonWidth, ImGui::GetFrameHeight())))
                tool = static_cast<TerrainSculptTool>(i);
            if (selected)
                ImGui::PopStyleColor();
        }
    }

    ImGui::Spacing();
    TerrainBrushController::DrawCommonBrushSettings();

    if (TerrainBrush::GetToolState().sculptTool == TerrainSculptTool::Flatten)
    {
        ImGui::Spacing();
        if (UI::BeginPropertyTable("FlattenSettings"))
        {
            float worldTarget = TerrainBrush::GetToolState().flattenTargetNormHeight * asset.GetMaxHeight();
            UI::PropertyLabel("Target Height");
            if (ImGui::DragFloat("##FlattenWorldH", &worldTarget, 0.25f, 0.0f, asset.GetMaxHeight(), "%.2f m", ImGuiSliderFlags_AlwaysClamp))
            {
                TerrainBrush::GetToolState().flattenTargetNormHeight = std::clamp(worldTarget / std::max(asset.GetMaxHeight(), 1e-3f), 0.0f, 1.0f);
            }
            UI::EndPropertyTable();
        }
        ImGui::TextWrapped("Ctrl + click the terrain to sample a height.");
    }
    else if (TerrainBrush::GetToolState().sculptTool == TerrainSculptTool::Ramp)
    {
        ImGui::Spacing();
        if (TerrainBrush::GetToolState().rampHasStart)
        {
            ImGui::Text("Ramp Start: (%.1f, %.1f, %.1f)",
                TerrainBrush::GetToolState().rampStartLocal.x, TerrainBrush::GetToolState().rampStartLocal.y, TerrainBrush::GetToolState().rampStartLocal.z);
            if (ImGui::SmallButton("Clear Start Point"))
                TerrainBrush::GetToolState().rampHasStart = false;
        }
        else
        {
            ImGui::TextWrapped("Ctrl + click to set the ramp start, then drag to its end.");
        }
    }
    else if (TerrainBrush::GetToolState().sculptTool == TerrainSculptTool::Noise)
    {
        ImGui::Spacing();
        if (UI::BeginPropertyTable("NoiseSettings"))
        {
            UI::PropertyLabel("Frequency");
            ImGui::DragFloat("##NoiseFreq", &TerrainBrush::GetToolState().noiseFrequency, 0.001f, 0.005f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);

            UI::PropertyLabel("Seed");
            ImGui::DragInt("##NoiseSeed", &TerrainBrush::GetToolState().noiseSeed, 1.0f, 0, 999999);
            UI::EndPropertyTable();
        }
    }
    TerrainBrushController::DrawBrushMask();
}

}
