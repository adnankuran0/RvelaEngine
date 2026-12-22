#include "editorpch.h"
#include "TerrainPaintTool.h"
#include "TerrainBrushController.h"
#include "InspectorUIUtils.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include "Asset/AssetManager.h"
#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"
#include <algorithm>
#include <cmath>

namespace rv {
void TerrainPaintTool::ApplyDab(TerrainAsset& asset,
                   const glm::vec3& centerLocal,
                   float localRadius,
                   float dt,
                   bool shiftDown)
{
    const uint32_t res = asset.GetSplatResolution();
    if (res == 0 || localRadius <= 1e-4f)
        return;

    const int targetLayer = std::clamp(TerrainBrushController::GetToolState().selectedLayer, 0, static_cast<int>(MAX_TERRAIN_LAYERS) - 1);
    if (!asset.GetLayer(targetLayer).enabled)
    {
        asset.GetLayerMutable(targetLayer).enabled = true;
        asset.MarkLayersDirty();
    }

    const BrushDabSampler sampler = TerrainBrushController::MakeBrushDabSampler(localRadius);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    auto& splat0 = asset.GetSplatMapMutable(0);
    auto& splat1 = asset.GetSplatMapMutable(1);
    const float desiredWeight = shiftDown ? 0.0f : TerrainBrushController::GetToolState().paintTargetWeight;

    for (uint32_t z = minZ; z <= maxZ; ++z)
    {
        float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = minX; x <= maxX; ++x)
        {
            float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            glm::vec2 p = asset.UVToLocalXZ(u, v);
            float falloffW = sampler.Sample(p.x - centerLocal.x, p.y - centerLocal.z);
            if (falloffW <= 0.0f)
                continue;

            const size_t baseIdx = (static_cast<size_t>(z) * res + x) * 4;
            std::array<float, 8> weights{};
            for (int c = 0; c < 4; ++c)
            {
                weights[c] = static_cast<float>(splat0[baseIdx + c]) / 255.0f;
                weights[4 + c] = static_cast<float>(splat1[baseIdx + c]) / 255.0f;
            }

            float alpha = std::clamp(falloffW * TerrainBrushController::GetToolState().brushStrength * dt * 12.0f, 0.0f, 1.0f);
            float newTargetW = glm::mix(weights[targetLayer], desiredWeight, alpha);
            weights[targetLayer] = std::clamp(newTargetW, 0.0f, 1.0f);

            float otherSum = 0.0f;
            for (int i = 0; i < 8; ++i)
            {
                if (i != targetLayer)
                    otherSum += weights[i];
            }

            float remaining = std::max(0.0f, 1.0f - weights[targetLayer]);
            if (otherSum > 1e-5f)
            {
                float scale = remaining / otherSum;
                for (int i = 0; i < 8; ++i)
                {
                    if (i != targetLayer)
                        weights[i] *= scale;
                }
            }
            else if (remaining > 1e-5f)
            {
                int fallbackLayer = (targetLayer == 0) ? 1 : 0;
                weights[fallbackLayer] = remaining;
            }

            for (int c = 0; c < 4; ++c)
            {
                splat0[baseIdx + c] = static_cast<uint8_t>(std::clamp(std::round(weights[c] * 255.0f), 0.0f, 255.0f));
                splat1[baseIdx + c] = static_cast<uint8_t>(std::clamp(std::round(weights[4 + c] * 255.0f), 0.0f, 255.0f));
            }
        }
    }

    asset.MarkSplatsDirty(minX, minZ, maxX, maxZ);
    TerrainBrushController::GetActiveStroke().splatRect.Expand(minX, minZ, maxX, maxZ);
}


void TerrainPaintTool::DrawBrush()
{
    TerrainBrushController::DrawCommonBrushSettings();

    if (UI::BeginPropertyTable("PaintTargetWeightTable"))
    {
        UI::PropertyLabel("Target Opacity");
        ImGui::DragFloat("##PaintTargetW", &TerrainBrushController::GetToolState().paintTargetWeight, 0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

        UI::EndPropertyTable();
    }
    TerrainBrushController::DrawBrushMask();
}

void TerrainPaintTool::DrawLayers(Scene& scene, TerrainAsset& asset)
{
    auto& selected = TerrainBrushController::GetToolState().selectedLayer;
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

    if (fillLayer)
    {
        const uint32_t res = asset.GetSplatResolution();
        if (res > 0)
        {
            TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
            auto before0 = asset.GetSplatMap(0);
            auto before1 = asset.GetSplatMap(1);

            auto& dst0 = asset.GetSplatMapMutable(0);
            auto& dst1 = asset.GetSplatMapMutable(1);
            std::fill(dst0.begin(), dst0.end(), 0);
            std::fill(dst1.begin(), dst1.end(), 0);

            const size_t pixelCount = static_cast<size_t>(res) * res;
            if (selected < 4)
            {
                for (size_t p = 0; p < pixelCount; ++p)
                    dst0[p * 4 + selected] = 255;
            }
            else
            {
                int ch = selected - 4;
                for (size_t p = 0; p < pixelCount; ++p)
                    dst1[p * 4 + ch] = 255;
            }

            editLayer.enabled = true;
            asset.MarkLayersDirty();
            asset.MarkAllSplatsDirty();

            CommandHistory::Get().Execute(std::make_unique<TerrainSplatStrokeCommand>(
                asset.GetUUID(), fullRect,
                std::move(before0), std::move(before1),
                asset.GetSplatMap(0), asset.GetSplatMap(1),
                "Fill Terrain Layer"));
            scene.SetDirty(true);
        }
    }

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
                layerChanged |= TerrainBrushController::DrawAssetDropField("Albedo", editLayer.albedoTextureUUID, "Drop Albedo", TerrainBrushController::IsTextureAssetPath);

                UI::PropertyLabel("Normal Texture");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Normal", editLayer.normalTextureUUID, "Drop Normal", TerrainBrushController::IsTextureAssetPath);

                UI::PropertyLabel("Roughness Map");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Rough", editLayer.roughnessTextureUUID, "Drop Roughness", TerrainBrushController::IsTextureAssetPath);

                UI::PropertyLabel("Metallic Map");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Metal", editLayer.metallicTextureUUID, "Drop Metallic", TerrainBrushController::IsTextureAssetPath);

                UI::PropertyLabel("ARM Texture");
                layerChanged |= TerrainBrushController::DrawAssetDropField("ARM", editLayer.armTextureUUID, "Drop ARM", TerrainBrushController::IsTextureAssetPath);

                UI::PropertyLabel("Height Map");
                layerChanged |= TerrainBrushController::DrawAssetDropField("Height", editLayer.heightTextureUUID, "Drop Height", TerrainBrushController::IsTextureAssetPath);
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

} // namespace rv

