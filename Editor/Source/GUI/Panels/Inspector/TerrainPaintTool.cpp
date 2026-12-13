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


void TerrainPaintTool::DrawTab(Scene& scene, TerrainAsset& asset)
{
    ImGui::Spacing();
    TerrainBrushController::DrawCommonBrushSliders();

    if (UI::BeginPropertyTable("PaintTargetWeightTable"))
    {
        UI::PropertyLabel("Target Opacity");
        ImGui::SliderFloat("##PaintTargetW", &TerrainBrushController::GetToolState().paintTargetWeight, 0.0f, 1.0f, "%.2f");

        if (TerrainBrushController::DrawLayerTextureFilterCombo(asset))
            scene.SetDirty(true);

        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("Material Splat Layers");

    for (int i = 0; i < static_cast<int>(MAX_TERRAIN_LAYERS); ++i)
    {
        ImGui::PushID(i);
        TerrainLayer& layer = asset.GetLayerMutable(i);
        bool isSelected = (TerrainBrushController::GetToolState().selectedLayer == i);

        if (isSelected)
        {
            ImVec4 acc = GetAccentColor();
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(acc.x, acc.y, acc.z, 0.45f));
        }

        std::string headerLabel = std::to_string(i) + ": " + layer.name + (layer.enabled ? "" : " (Disabled)");
        bool clicked = ImGui::Selectable(headerLabel.c_str(), isSelected, ImGuiSelectableFlags_AllowItemOverlap);
        if (clicked)
            TerrainBrushController::GetToolState().selectedLayer = i;

        if (isSelected)
            ImGui::PopStyleColor();

        ImGui::PopID();
    }

    TerrainBrushController::GetToolState().selectedLayer = std::clamp(TerrainBrushController::GetToolState().selectedLayer, 0, static_cast<int>(MAX_TERRAIN_LAYERS) - 1);
    TerrainLayer& editLayer = asset.GetLayerMutable(TerrainBrushController::GetToolState().selectedLayer);

    ImGui::Spacing();
    if (ImGui::Button("Fill Terrain With Active Layer", ImVec2(-FLT_MIN, 24.0f)))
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
            if (TerrainBrushController::GetToolState().selectedLayer < 4)
            {
                for (size_t p = 0; p < pixelCount; ++p)
                    dst0[p * 4 + TerrainBrushController::GetToolState().selectedLayer] = 255;
            }
            else
            {
                int ch = TerrainBrushController::GetToolState().selectedLayer - 4;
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

    ImGui::Spacing();
    ImGui::PushID(TerrainBrushController::GetToolState().selectedLayer + 100);
    bool layerChanged = false;
    if (UI::BeginPropertyTable("ActiveLayerProps"))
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
        layerChanged |= TerrainBrushController::DrawAssetDropField("Albedo", editLayer.albedoTextureUUID, "Drop Albedo Texture", TerrainBrushController::IsTextureAssetPath);

        UI::PropertyLabel("Normal Texture");
        layerChanged |= TerrainBrushController::DrawAssetDropField("Normal", editLayer.normalTextureUUID, "Drop Normal Texture", TerrainBrushController::IsTextureAssetPath);

        UI::PropertyLabel("Roughness Map");
        layerChanged |= TerrainBrushController::DrawAssetDropField("Rough", editLayer.roughnessTextureUUID, "Drop Roughness Texture", TerrainBrushController::IsTextureAssetPath);

        UI::PropertyLabel("Metallic Map");
        layerChanged |= TerrainBrushController::DrawAssetDropField("Metal", editLayer.metallicTextureUUID, "Drop Metallic Texture", TerrainBrushController::IsTextureAssetPath);

        UI::PropertyLabel("ARM Texture");
        layerChanged |= TerrainBrushController::DrawAssetDropField("ARM", editLayer.armTextureUUID, "Drop ARM Texture", TerrainBrushController::IsTextureAssetPath);

        UI::PropertyLabel("Height Map");
        layerChanged |= TerrainBrushController::DrawAssetDropField("Height", editLayer.heightTextureUUID, "Drop Height Texture", TerrainBrushController::IsTextureAssetPath);

        UI::PropertyLabel("Tint Color");
        layerChanged |= ImGui::ColorEdit4("##Tint", &editLayer.tintColor.x);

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

        UI::EndPropertyTable();
    }
    ImGui::PopID();

    if (layerChanged)
    {
        asset.RebuildDependencies();
        asset.MarkLayersDirty();
        scene.SetDirty(true);
    }
}

} // namespace rv

