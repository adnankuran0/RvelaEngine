#include "editorpch.h"
#include "TerrainPaintUI.h"
#include "TerrainBrushController.h"
#include "GUI/Panels/Inspector/InspectorUIUtils.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include "Asset/AssetManager.h"
#include <algorithm>
#include <cmath>

namespace rv {

void TerrainPaintUI::DrawBrush()
{
    TerrainBrushController::DrawCommonBrushSettings();

    if (UI::BeginPropertyTable("PaintTargetWeightTable"))
    {
        UI::PropertyLabel("Target Opacity");
        ImGui::DragFloat("##PaintTargetW", &TerrainBrush::GetToolState().paintTargetWeight, 0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

        UI::EndPropertyTable();
    }
    TerrainBrushController::DrawBrushMask();
}

void TerrainPaintUI::DrawLayers(Scene& scene, TerrainAsset& asset)
{
    auto& selected = TerrainBrush::GetToolState().selectedLayer;
    selected = std::clamp(selected, 0, static_cast<int>(MAX_TERRAIN_LAYERS) - 1);

    if (ImGui::Button("Fill"))
        ImGui::OpenPopup("FillTerrainLayer");
    bool fillLayer = false;
    if (ImGui::BeginPopup("FillTerrainLayer"))
    {
        fillLayer = ImGui::MenuItem("Fill Terrain With Selected Layer");
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##TerrainLayer", asset.GetLayer(selected).name.c_str()))
    {
        for (int i = 0; i < static_cast<int>(MAX_TERRAIN_LAYERS); ++i)
        {
            const TerrainLayer& layer = asset.GetLayer(i);
            const std::string label = layer.name + (layer.enabled ? "" : " (Disabled)");
            ImGui::PushID(i);
            if (ImGui::Selectable(label.c_str(), selected == i))
                selected = i;
            if (selected == i)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    TerrainLayer& editLayer = asset.GetLayerMutable(selected);
    TerrainBrushController::DrawTexturePreview(editLayer.albedoTextureUUID);

    if (fillLayer)
        TerrainBrush::FillLayer(scene, asset, selected);

    bool layerChanged = false;
    if (ImGui::BeginTabBar("LayerSettings", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        if (ImGui::BeginTabItem("Textures"))
        {
            if (UI::BeginPropertyTable("LayerTextures"))
            {
                UI::PropertyLabel("Enabled");
                layerChanged |= ImGui::Checkbox("##LayerEnabled", &editLayer.enabled);

                UI::PropertyLabel("Name");
                char nameBuf[64]{};
                std::snprintf(nameBuf, sizeof(nameBuf), "%s", editLayer.name.c_str());
                if (ImGui::InputText("##LayerName", nameBuf, sizeof(nameBuf)))
                {
                    editLayer.name = nameBuf;
                    layerChanged = true;
                }

                UI::PropertyLabel("Albedo Texture");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Albedo", editLayer.albedoTextureUUID, "Drop Albedo", TerrainBrushController::IsTextureAssetPath, true);

                UI::PropertyLabel("Normal Texture");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Normal", editLayer.normalTextureUUID, "Drop Normal", TerrainBrushController::IsTextureAssetPath, true);

                UI::PropertyLabel("Roughness Map");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Rough", editLayer.roughnessTextureUUID, "Drop Roughness", TerrainBrushController::IsTextureAssetPath, true);

                UI::PropertyLabel("Metallic Map");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Metal", editLayer.metallicTextureUUID, "Drop Metallic", TerrainBrushController::IsTextureAssetPath, true);

                UI::PropertyLabel("ARM Texture");
                layerChanged |= TerrainBrushController::DrawAssetDropField("ARM", editLayer.armTextureUUID, "Drop ARM", TerrainBrushController::IsTextureAssetPath, true);

                UI::PropertyLabel("Height Map");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Height", editLayer.heightTextureUUID, "Drop Height", TerrainBrushController::IsTextureAssetPath, true);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Surface"))
        {
            if (UI::BeginPropertyTable("LayerSurface"))
            {
                UI::PropertyLabel("Tint Color");
                layerChanged |= ImGui::ColorEdit4("##Tint", &editLayer.tintColor.x, ImGuiColorEditFlags_NoInputs);

                UI::PropertyLabel("Tile Size (m)");
                layerChanged |= ImGui::DragFloat2("##TileSize", &editLayer.tileSize.x, 0.1f, 0.1f, 500.0f, "%.2f");

                UI::PropertyLabel("Tile Offset");
                layerChanged |= ImGui::DragFloat2("##TileOffset", &editLayer.tileOffset.x, 0.05f, -100.0f, 100.0f, "%.2f");

                UI::PropertyLabel("Normal Scale");
                layerChanged |= ImGui::SliderFloat("##NormScale", &editLayer.normalScale, 0.0f, 4.0f, "%.2f");

                UI::PropertyLabel("Roughness");
                layerChanged |= ImGui::SliderFloat("##RoughVal", &editLayer.roughness, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Metallic");
                layerChanged |= ImGui::SliderFloat("##MetalVal", &editLayer.metallic, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Ambient Occlusion");
                layerChanged |= ImGui::SliderFloat("##AOVal", &editLayer.ao, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Height Blend");
                layerChanged |= ImGui::SliderFloat("##HBlend", &editLayer.heightBlendStrength, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Slope Triplanar");
                layerChanged |= ImGui::Checkbox("##UseTriplanar", &editLayer.useTriplanar);

                if (editLayer.useTriplanar)
                {
                    UI::PropertyLabel("Triplanar Sharpness");
                    layerChanged |= ImGui::SliderFloat("##TriSharp", &editLayer.triplanarSharpness, 1.0f, 16.0f, "%.1f");
                }
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Placement"))
        {
            if (UI::BeginPropertyTable("LayerPlacement"))
            {
                UI::PropertyLabel("Auto Slope Placement");
                if (ImGui::Checkbox("##AutoSlope", &editLayer.autoBySlope))
                {
                    if (editLayer.autoBySlope)
                        editLayer.enabled = true;
                    layerChanged = true;
                }

                if (editLayer.autoBySlope)
                {
                    UI::PropertyLabel("Slope Range (deg)");
                    layerChanged |= ImGui::DragFloatRange2("##AutoSlopeRange", &editLayer.minSlopeDeg, &editLayer.maxSlopeDeg, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

                    UI::PropertyLabel("Slope Blend (deg)");
                    layerChanged |= ImGui::SliderFloat("##AutoSlopeBlend", &editLayer.slopeBlendDeg, 0.5f, 35.0f, "%.1f deg");
                }

                if (TerrainBrushController::DrawLayerTextureFilterCombo(asset))
                    scene.SetDirty(true);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (layerChanged)
    {
        asset.RebuildDependencies();
        asset.MarkLayersDirty();
        scene.SetDirty(true);
    }
}

}
