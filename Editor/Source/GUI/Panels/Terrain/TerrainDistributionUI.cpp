#include "editorpch.h"
#include "TerrainDistributionUI.h"
#include "GUI/Panels/Inspector/InspectorUIUtils.h"
#include "Tools/Terrain/TerrainDistribution.h"
#include "Asset/Types/TerrainAsset.h"
#include "ImGui/imgui_internal.h"
#include <algorithm>

namespace rv {

using TerrainDistribution::DistributionSettings;

namespace {

struct EditGesture
{
    uint64_t Group()
    {
        static uint64_t nextGroup = 0;
        const ImGuiID active = ImGui::GetActiveID();
        const int frame = ImGui::GetFrameCount();
        if (active == 0)
            group = 0;
        else if (active != item || frame > lastFrame + 1 || ImGui::GetCurrentContext()->ActiveIdIsJustActivated)
            group = ++nextGroup;
        item = active;
        lastFrame = frame;
        return group;
    }

    ImGuiID item = 0;
    int lastFrame = 0;
    uint64_t group = 0;
};

void DrawLayerFilter(const TerrainAsset& asset, int& selected)
{
    const char* label = selected < 0 ? "All Layers" : asset.GetLayer(selected).name.c_str();
    if (ImGui::BeginCombo("##LayerFilter", label))
    {
        if (ImGui::Selectable("All Layers", selected < 0))
            selected = -1;
        for (int layer = 0; layer < static_cast<int>(MAX_TERRAIN_LAYERS); ++layer)
        {
            ImGui::PushID(layer);
            if (ImGui::Selectable(asset.GetLayer(layer).name.c_str(), selected == layer))
                selected = layer;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}

void DrawDistributionSettings(const TerrainAsset& asset, DistributionSettings& settings, const char* scatterLabel)
{
    if (!ImGui::BeginTabBar("DistributionSettings"))
        return;

    if (ImGui::BeginTabItem("Clumping"))
    {
        if (UI::BeginPropertyTable("ClumpingFields"))
        {
            UI::PropertyLabel("Seed");
            ImGui::InputInt("##Seed", &settings.seed, 0);
            UI::PropertyLabel("Patch Diameter");
            const float minDiameter = TerrainDistribution::MinPatchDiameter(asset);
            const float maxDiameter = std::max(minDiameter + 1.0f, std::max(asset.GetWorldWidth(), asset.GetWorldLength()));
            ImGui::DragFloat("##Diameter", &settings.diameter, 0.5f, minDiameter, maxDiameter, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
            UI::PropertyLabel("Patch Frequency");
            ImGui::SliderFloat("##Frequency", &settings.patchFrequency, 0.0f, 1.0f, "%.2f");
            UI::PropertyLabel("Size Variation");
            ImGui::SliderFloat("##Variation", &settings.sizeVariation, 0.0f, 1.0f, "%.2f");
            UI::PropertyLabel("Soft Edges");
            ImGui::SliderFloat("##Softness", &settings.edgeSoftness, 0.08f, 0.95f, "%.2f");
            UI::PropertyLabel(scatterLabel);
            ImGui::SliderFloat("##Scatter", &settings.scatter, 0.0f, 1.0f, "%.2f");
            UI::EndPropertyTable();
        }
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Filters"))
    {
        if (UI::BeginPropertyTable("DistributionFilters"))
        {
            const float maxHeight = std::max(1.0f, asset.GetMaxHeight());
            UI::PropertyLabel("Height Range");
            ImGui::DragFloatRange2("##Height", &settings.minHeight, &settings.maxHeight, 0.25f, 0.0f, maxHeight, "%.1f", "%.1f");
            UI::PropertyLabel("Slope Range");
            ImGui::DragFloatRange2("##Slope", &settings.minSlope, &settings.maxSlope, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");
            UI::PropertyLabel("Terrain Layer");
            DrawLayerFilter(asset, settings.layer);
            if (settings.layer >= 0)
            {
                UI::PropertyLabel("Min Layer Weight");
                ImGui::SliderFloat("##LayerWeight", &settings.minLayerWeight, 0.0f, 1.0f, "%.2f");
            }
            UI::EndPropertyTable();
        }
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

}

void TerrainDistributionUI::DrawFolliage(Scene& scene, TerrainAsset& asset, size_t prototype)
{
    static DistributionSettings settings;
    static float density = 0.85f;
    static EditGesture gesture;

    TerrainDistribution::ClampDistributionSettings(asset, settings);
    const auto previous = settings;
    const bool generate = ImGui::Button("Generate Now");
    bool changed = false;

    if (UI::BeginPropertyTable("FolliageDistribution"))
    {
        UI::PropertyLabel("Peak Density");
        changed |= ImGui::SliderFloat("##Density", &density, 0.0f, 1.0f, "%.2f");
        UI::PropertyLabel("Replace Existing");
        ImGui::Checkbox("##Replace", &settings.replace);
        UI::EndPropertyTable();
    }
    DrawDistributionSettings(asset, settings, "Gap Density");

    const uint64_t group = gesture.Group();
    if (generate || changed || settings != previous)
        TerrainDistribution::ApplyFolliage(scene, asset, prototype, settings, density, generate ? 0 : group);
}

void TerrainDistributionUI::DrawProps(Scene& scene, TerrainAsset& asset, size_t prototype)
{
    static DistributionSettings settings = [] {
        DistributionSettings value;
        value.diameter = 42.0f;
        value.scatter = 0.08f;
        return value;
    }();
    static int count = 250;
    static int propsPerPatch = 8;
    static float spacing = 4.0f;
    static EditGesture gesture;

    TerrainDistribution::ClampDistributionSettings(asset, settings);
    const auto previous = settings;
    const bool generate = ImGui::Button("Generate Now");
    bool changed = false;

    if (UI::BeginPropertyTable("PropDistribution"))
    {
        UI::PropertyLabel("Target Count");
        changed |= ImGui::DragInt("##Count", &count, 1.0f, 1, 50000, "%d", ImGuiSliderFlags_AlwaysClamp);
        UI::PropertyLabel("Props per Patch");
        changed |= ImGui::DragInt("##PropsPerPatch", &propsPerPatch, 0.25f, 1, 250, "%d", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Average target used to choose the number of patches.");
        UI::PropertyLabel("Min Spacing");
        changed |= ImGui::DragFloat("##Spacing", &spacing, 0.1f, 0.25f, 200.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
        UI::PropertyLabel("Replace Selected");
        ImGui::Checkbox("##Replace", &settings.replace);
        UI::EndPropertyTable();
    }
    DrawDistributionSettings(asset, settings, "Scatter Chance");

    const uint64_t group = gesture.Group();
    if (generate || changed || settings != previous)
        TerrainDistribution::ApplyProps(scene, asset, prototype, settings, count, propsPerPatch, spacing, generate ? 0 : group);
}

}
