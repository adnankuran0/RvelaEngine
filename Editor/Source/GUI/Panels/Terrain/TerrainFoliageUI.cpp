#include "editorpch.h"
#include "Renderer/Impostors.h"
#include "TerrainFoliageUI.h"
#include "Render/PreviewRenderer.h"
#include "TerrainDistributionUI.h"
#include "Tools/Terrain/TerrainDistribution.h"
#include "TerrainBrushController.h"
#include "GUI/Panels/Inspector/InspectorUIUtils.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include "Asset/AssetManager.h"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace rv {

namespace {

std::string PrototypeLabel(std::string_view name, std::string_view oldLabel, std::string_view newLabel)
{
    if (name == oldLabel)
        return std::string(newLabel);
    if (name.starts_with(oldLabel) && name.size() > oldLabel.size() + 1 && name[oldLabel.size()] == ' ')
    {
        const auto index = name.substr(oldLabel.size() + 1);
        if (std::all_of(index.begin(), index.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return std::string(newLabel) + " " + std::string(index);
    }
    return std::string(name);
}

template<typename Prototypes>
void DrawPrototypePicker(const Prototypes& prototypes, int& selected, std::string_view oldLabel, std::string_view newLabel)
{
    selected = std::clamp(selected, 0, static_cast<int>(prototypes.size()) - 1);
    const std::string preview = PrototypeLabel(prototypes[selected].name, oldLabel, newLabel);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##Prototype", preview.c_str()))
    {
        for (int i = 0; i < static_cast<int>(prototypes.size()); ++i)
        {
            ImGui::PushID(i);
            const std::string label = PrototypeLabel(prototypes[i].name, oldLabel, newLabel);
            if (ImGui::Selectable(label.c_str(), selected == i))
                selected = i;
            if (selected == i)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}

}

void TerrainFoliageUI::DrawFolliageBrush()
{
    TerrainBrushController::DrawCommonBrushSettings();

    if (UI::BeginPropertyTable("FolliageBrushExtra"))
    {
        UI::PropertyLabel("Target Density");
        ImGui::DragFloat("##FolliageTargetD", &TerrainBrush::GetToolState().folliageTargetDensity, 0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        UI::EndPropertyTable();
    }
    TerrainBrushController::DrawBrushMask();
}

void TerrainFoliageUI::DrawFolliagePrototypes(Scene& scene, TerrainAsset& asset)
{
    const auto& protos = asset.GetGrassPrototypes();
    ImGui::BeginDisabled(protos.size() >= MAX_TERRAIN_GRASS_PROTOTYPES);
    if (ImGui::Button("Add"))
    {
        TerrainGrassPrototype proto;
        proto.name = "Folliage " + std::to_string(protos.size());
        TerrainBrush::GetToolState().selectedFolliageProto = static_cast<int>(asset.AddGrassPrototype(proto));
        scene.SetDirty(true);
    }
    ImGui::EndDisabled();

    if (protos.empty())
    {
        ImGui::TextWrapped("No folliage prototypes added yet.");
        return;
    }

    auto& selected = TerrainBrush::GetToolState().selectedFolliageProto;
    ImGui::SameLine();
    if (ImGui::Button("Actions"))
        ImGui::OpenPopup("PrototypeActions");
    bool fillPrototype = false;
    bool removePrototype = false;
    if (ImGui::BeginPopup("PrototypeActions"))
    {
        fillPrototype = ImGui::MenuItem("Fill Density");
        removePrototype = ImGui::MenuItem("Remove Prototype");
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    DrawPrototypePicker(protos, selected, "Grass", "Folliage");

    if (fillPrototype)
        TerrainBrush::FillFoliage(scene, asset, selected);
    if (removePrototype)
    {
        const auto prototype = static_cast<size_t>(selected);
        asset.RemoveGrassPrototype(prototype);
        TerrainDistribution::OnFolliagePrototypeRemoved(scene, asset, prototype);
        TerrainBrush::GetToolState().selectedFolliageProto = std::max(0, TerrainBrush::GetToolState().selectedFolliageProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    TerrainGrassPrototype& proto = asset.GetGrassPrototypeMutable(selected);
    const bool prefab = proto.prefabUUID.IsValid();
    const auto source = prefab ? proto.prefabUUID : proto.meshUUID;
    if (source.IsValid())
    {
        PropPreviewParams params;
        params.sourceUUID = source;
        params.isPrefab = prefab;
        params.materialOverrideUUID = proto.materialUUID;
        params.albedoOverrideUUID = proto.albedoTextureUUID;
        params.doubleSided = true;
        params.alphaCutoff = proto.alphaCutoff;
        params.useAlphaScissor = proto.albedoTextureUUID.IsValid();
        const glm::vec3 midGrad = glm::mix(glm::vec3(proto.baseColor), glm::vec3(proto.tipColor), 0.5f);
        if (proto.albedoTextureUUID.IsValid())
            params.tintColor = glm::vec4(glm::mix(glm::vec3(1.0f), midGrad, proto.albedoTintStrength), 1.0f);
        else if (!prefab && !proto.materialUUID.IsValid())
            params.tintColor = glm::vec4(midGrad, 1.0f);
        const GLuint preview = PreviewRenderer::Get().GetPropPreview(params);
        if (preview)
            ImGui::Image(static_cast<ImTextureID>(preview), ImVec2(128, 128));
        else
            ImGui::TextDisabled("Preview unavailable");
    }
    bool changed = false;
    if (ImGui::BeginTabBar("FolliagePrototype", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        if (ImGui::BeginTabItem("Source"))
        {
            if (UI::BeginPropertyTable("FolliageSource"))
            {
                UI::PropertyLabel("Name");
                char nameBuf[64]{};
                const std::string label = PrototypeLabel(proto.name, "Grass", "Folliage");
                std::snprintf(nameBuf, sizeof(nameBuf), "%s", label.c_str());
                if (ImGui::InputText("##FolliageName", nameBuf, sizeof(nameBuf)))
                {
                    proto.name = nameBuf;
                    changed = true;
                }

                UI::PropertyLabel("Prefab (.rprefab)");
                changed |= TerrainBrushController::DrawAssetDropFieldCustom("FolliagePrefab", proto.prefabUUID, "Drop Prefab or Model", TerrainBrushController::ResolvePrefabDropUUID);

                UI::PropertyLabel(prefab ? "Fallback Mesh" : "Mesh");
                changed |= TerrainBrushController::DrawAssetDropField("FolliageMesh", proto.meshUUID, "Crossed Blades", TerrainBrushController::IsMeshAssetPath);

                UI::PropertyLabel("Albedo Texture");
                changed |= TerrainBrushController::DrawAssetDropField("FolliageTex", proto.albedoTextureUUID, "Drop Albedo", TerrainBrushController::IsTextureAssetPath);

                UI::PropertyLabel("Material");
                changed |= TerrainBrushController::DrawAssetDropField("FolliageMat", proto.materialUUID, prefab ? "Prefab Materials" : "Folliage Shader", TerrainBrushController::IsMaterialAssetPath);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Look"))
        {
            if (UI::BeginPropertyTable("FolliageLook"))
            {
                if (proto.albedoTextureUUID.IsValid())
                {
                    UI::PropertyLabel("Color Tint Strength");
                    changed |= ImGui::SliderFloat("##FolliageAlbedoTint", &proto.albedoTintStrength, 0.0f, 1.0f, "%.2f");
                }

                UI::PropertyLabel("Base Color");
                changed |= ImGui::ColorEdit4("##BaseCol", &proto.baseColor.x, ImGuiColorEditFlags_NoInputs);

                UI::PropertyLabel("Tip Color");
                changed |= ImGui::ColorEdit4("##TipCol", &proto.tipColor.x, ImGuiColorEditFlags_NoInputs);

                UI::PropertyLabel("Dry Color");
                changed |= ImGui::ColorEdit4("##DryCol", &proto.dryColor.x, ImGuiColorEditFlags_NoInputs);

                UI::PropertyLabel("Color Randomness");
                changed |= ImGui::SliderFloat("##FolliageColRand", &proto.colorRandomness, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Translucency");
                changed |= ImGui::SliderFloat("##FolliageTranslucency", &proto.translucency, 0.0f, 1.5f, "%.2f");

                UI::PropertyLabel("Ground Blend");
                changed |= ImGui::SliderFloat("##FolliageGroundBlend", &proto.groundBlend, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                if (proto.groundBlend > 0.0f)
                {
                    UI::PropertyLabel("Ground Blend Height");
                    changed |= ImGui::SliderFloat("##FolliageGroundBlendH", &proto.groundBlendHeight, 0.05f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                }

                UI::PropertyLabel("Wind Strength");
                changed |= ImGui::SliderFloat("##FolliageWindStr", &proto.windStrength, 0.0f, 2.5f, "%.2f");

                UI::PropertyLabel("Wind Speed");
                changed |= ImGui::SliderFloat("##FolliageWindSpd", &proto.windSpeed, 0.0f, 8.0f, "%.2f");

                UI::PropertyLabel("Character Bending");
                changed |= ImGui::Checkbox("##FolliageBend", &proto.enableBending);

                UI::PropertyLabel("Alpha Cutoff");
                changed |= ImGui::SliderFloat("##FolliageCutoff", &proto.alphaCutoff, 0.01f, 0.95f, "%.2f");

                UI::PropertyLabel("Cast Shadows");
                changed |= ImGui::Checkbox("##FolliageShadow", &proto.castShadows);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Growth"))
        {
            if (UI::BeginPropertyTable("FolliageGrowth"))
            {
                UI::PropertyLabel("Width Range (m)");
                changed |= ImGui::DragFloatRange2("##WidthRange", &proto.minWidth, &proto.maxWidth, 0.02f, 0.05f, 10.0f, "%.2f", "%.2f");

                UI::PropertyLabel("Height Range (m)");
                changed |= ImGui::DragFloatRange2("##HeightRange", &proto.minHeight, &proto.maxHeight, 0.02f, 0.05f, 10.0f, "%.2f", "%.2f");

                UI::PropertyLabel("Y Offset");
                changed |= ImGui::DragFloat("##FolliageYOffset", &proto.yOffset, 0.01f, -10.0f, 10.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);

                UI::PropertyLabel("Position Jitter");
                changed |= ImGui::SliderFloat("##FolliageJitter", &proto.positionJitter, 0.0f, 1.5f, "%.2f");

                UI::PropertyLabel("Rotation Randomness");
                changed |= ImGui::SliderFloat("##FolliageRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Tilt Randomness");
                changed |= ImGui::SliderFloat("##FolliageTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Density (per m2)");
                changed |= ImGui::SliderFloat("##FolliageDensityMult", &proto.densityMultiplier, 0.1f, 12.0f, "%.2f");

                UI::PropertyLabel("Clump Strength");
                changed |= ImGui::SliderFloat("##FolliageClumpStr", &proto.clumpStrength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                if (proto.clumpStrength > 0.0f)
                {
                    UI::PropertyLabel("Clump Scale");
                    changed |= ImGui::DragFloat("##FolliageClumpScale", &proto.clumpScale, 0.25f, 1.0f, 100.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
                }

                UI::PropertyLabel("Max Distance");
                changed |= ImGui::SliderFloat("##FolliageMaxDist", &proto.maxDistance, 10.0f, 400.0f, "%.0f m");

                UI::PropertyLabel("Fade Range");
                changed |= ImGui::SliderFloat("##FolliageFade", &proto.fadeRange, 1.0f, 100.0f, "%.1f m");

                UI::PropertyLabel("Slope Range (deg)");
                changed |= ImGui::DragFloatRange2("##FolliageSlope", &proto.minSlopeDeg, &proto.maxSlopeDeg, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

                UI::PropertyLabel("Align To Normal");
                changed |= ImGui::Checkbox("##FolliageAlign", &proto.alignToNormal);

                UI::PropertyLabel("Hi-Z Occlusion");
                changed |= ImGui::Checkbox("##FolliageHiZ", &proto.hiZOcclusion);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Generate"))
        {
            TerrainDistributionUI::DrawFolliage(scene, asset, static_cast<size_t>(selected));
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (changed)
    {
        asset.RebuildDependencies();
        asset.MarkGrassDirty();
        scene.SetDirty(true);
    }
}

void TerrainFoliageUI::DrawPropBrush()
{
    auto& state = TerrainBrush::GetToolState();
    ImGui::Checkbox("Single Prop", &state.singleProp);
    if (state.singleProp)
    {
        ImGui::TextWrapped("Click to place. Shift-click removes the nearest selected prop within the erase radius.");
        ImGui::SliderFloat("Erase Radius", &state.brushRadius, 0.5f, 150.0f, "%.1f m");
        return;
    }
    if (UI::BeginPropertyTable("PropBrushTable"))
    {
        UI::PropertyLabel("Radius");
        ImGui::DragFloat("##PropBrushRadius", &TerrainBrush::GetToolState().brushRadius, 0.25f, 0.5f, 150.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Instances");
        ImGui::DragInt("##PropBrushCount", &TerrainBrush::GetToolState().propBrushDensity, 0.15f, 1, 25, "%d", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Min Spacing");
        ImGui::DragFloat("##PropSpacing", &TerrainBrush::GetToolState().propMinSpacing, 0.05f, 0.2f, 30.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Stroke Spacing");
        ImGui::DragFloat("##PropStrokeSpacing", &TerrainBrush::GetToolState().brushSpacing, 0.01f, 0.05f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        UI::EndPropertyTable();
    }
    ImGui::TextWrapped("Hold Shift while brushing to erase props.");
}

namespace {
AssetUUID pendingPhysicsAsset = AssetUUID::Invalid();
size_t pendingPhysicsPrototype = 0;

void CommitPendingPropPhysics()
{
    if (!pendingPhysicsAsset.IsValid()) return;
    if (auto asset = AssetManager::Get().GetAssetIfLoaded<TerrainAsset>(pendingPhysicsAsset))
        asset->MarkTreePhysicsDirty(pendingPhysicsPrototype);
    pendingPhysicsAsset = AssetUUID::Invalid();
}
}

void TerrainFoliageUI::FlushPropPhysics()
{
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        CommitPendingPropPhysics();
}

void TerrainFoliageUI::DrawPropPrototypes(Scene& scene, TerrainAsset& asset)
{
    auto& protos = asset.GetTreePrototypesMutable();
    ImGui::BeginDisabled(protos.size() >= MAX_TERRAIN_TREE_PROTOTYPES);
    if (ImGui::Button("Add"))
    {
        TerrainTreePrototype proto;
        proto.name = "Prop " + std::to_string(protos.size());
        TerrainBrush::GetToolState().selectedPropProto = static_cast<int>(asset.AddTreePrototype(proto));
        scene.SetDirty(true);
    }
    ImGui::EndDisabled();

    if (protos.empty())
    {
        ImGui::TextWrapped("No prop prototypes added yet.");
        return;
    }

    auto& selected = TerrainBrush::GetToolState().selectedPropProto;
    ImGui::SameLine();
    if (ImGui::Button("Actions"))
        ImGui::OpenPopup("PrototypeActions");
    bool clearInstances = false;
    bool rerandomize = false;
    bool removePrototype = false;
    if (ImGui::BeginPopup("PrototypeActions"))
    {
        clearInstances = ImGui::MenuItem("Clear Placed Instances");
        rerandomize = ImGui::MenuItem("Rerandomize Placed Instances");
        removePrototype = ImGui::MenuItem("Remove Prototype");
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    DrawPrototypePicker(protos, selected, "Tree", "Prop");
    TerrainTreePrototype& proto = protos[selected];
    const bool prefab = proto.prefabUUID.IsValid();
    const auto source = prefab ? proto.prefabUUID : proto.meshUUID;
    if (source.IsValid())
    {
        PropPreviewParams params;
        params.sourceUUID = source;
        params.isPrefab = prefab;
        params.materialOverrideUUID = proto.materialUUID;
        const GLuint preview = PreviewRenderer::Get().GetPropPreview(params);
        if (preview)
            ImGui::Image(static_cast<ImTextureID>(preview), ImVec2(128, 128));
        else
            ImGui::TextDisabled("Preview unavailable");
    }
    ImGui::TextDisabled("%zu props placed", asset.GetTreeInstances().size());

    if (clearInstances)
        TerrainBrush::ClearProps(scene, asset, selected);
    if (removePrototype)
    {
        const auto prototype = static_cast<size_t>(selected);
        asset.RemoveTreePrototype(prototype);
        TerrainDistribution::OnPropPrototypeRemoved(scene, asset, prototype);
        TerrainBrush::GetToolState().selectedPropProto = std::max(0, TerrainBrush::GetToolState().selectedPropProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    if (rerandomize)
        TerrainBrush::RandomizeProps(scene, asset, selected);

    bool changed = false;
    const auto previous = proto;
    if (ImGui::BeginTabBar("PropPrototype", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        if (ImGui::BeginTabItem("Source"))
        {
            if (UI::BeginPropertyTable("PropSource"))
            {
                UI::PropertyLabel("Name");
                char nameBuf[64]{};
                const std::string label = PrototypeLabel(proto.name, "Tree", "Prop");
                std::snprintf(nameBuf, sizeof(nameBuf), "%s", label.c_str());
                if (ImGui::InputText("##PropName", nameBuf, sizeof(nameBuf)))
                {
                    proto.name = nameBuf;
                    changed = true;
                }

                UI::PropertyLabel("Prefab (.rprefab)");
                changed |= TerrainBrushController::DrawAssetDropFieldCustom("PropPrefab", proto.prefabUUID, "Drop Prefab or Model", TerrainBrushController::ResolvePrefabDropUUID);

                UI::PropertyLabel("Single Mesh");
                changed |= TerrainBrushController::DrawAssetDropField("PropMesh", proto.meshUUID, proto.prefabUUID.IsValid() ? "Using Prefab" : "Drop Mesh Asset", TerrainBrushController::IsMeshAssetPath);

                UI::PropertyLabel("Material Override");
                changed |= TerrainBrushController::DrawAssetDropField("PropMat", proto.materialUUID, proto.prefabUUID.IsValid() ? "Prefab Materials" : "Mesh Default Material", TerrainBrushController::IsMaterialAssetPath);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Placement"))
        {
            if (UI::BeginPropertyTable("PropPlacement"))
            {
                UI::PropertyLabel("Y Offset");
                changed |= ImGui::DragFloat("##PropYOffset", &proto.yOffset, 0.01f, -100, 100, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
                UI::PropertyLabel("Y Scale");
                changed |= ImGui::DragFloat("##PropYScale", &proto.yScale, 0.01f, 0.01f, 20, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
                UI::PropertyLabel("Ground Blend");
                changed |= ImGui::SliderFloat("##PropGroundBlend", &proto.groundBlend, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                if (proto.groundBlend > 0.0f)
                {
                    UI::PropertyLabel("Albedo Only");
                    changed |= ImGui::Checkbox("##PropBlendAlbedo", &proto.groundBlendAlbedoOnly);
                    UI::PropertyLabel("Blend Distance");
                    changed |= ImGui::DragFloat("##PropBlendDist", &proto.groundBlendDistance, 0.5f, 1.0f, 500.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
                    UI::PropertyLabel("Blend Height");
                    changed |= ImGui::DragFloat("##PropBlendHeight", &proto.groundBlendHeight, 0.01f, 0.01f, 10.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
                }
                UI::PropertyLabel("Scale Range");
                changed |= ImGui::DragFloatRange2("##PropScale", &proto.minScale, &proto.maxScale, 0.02f, 0.05f, 20.0f, "%.2f", "%.2f", ImGuiSliderFlags_AlwaysClamp);

                UI::PropertyLabel("Scale Randomness");
                changed |= ImGui::SliderFloat("##PropScaleRand", &proto.scaleRandomness, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

                UI::PropertyLabel("Rotation Axes");
                int axes = proto.fullRotation ? 1 : 0;
                if (ImGui::Combo("##PropRotationAxes", &axes, "Y Only\0All Axes\0"))
                {
                    proto.fullRotation = axes == 1;
                    changed = true;
                }

                UI::PropertyLabel("Rotation Randomness");
                if (ImGui::SliderFloat("##PropRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
                {
                    proto.randomYaw = (proto.rotationRandomness > 0.001f);
                    changed = true;
                }

                if (!proto.fullRotation)
                {
                    UI::PropertyLabel("Tilt Randomness");
                    changed |= ImGui::SliderFloat("##PropTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");
                }

                UI::PropertyLabel("Max Cull Distance");
                changed |= ImGui::SliderFloat("##PropDist", &proto.maxDistance, 20.0f, 2500.0f, "%.0f m");
                UI::PropertyLabel("Align To Slope");
                changed |= ImGui::Checkbox("##PropAlign", &proto.alignToNormal);

                UI::PropertyLabel("Cast Shadows");
                changed |= ImGui::Checkbox("##PropShadow", &proto.castShadows);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Impostor"))
        {
            if (UI::BeginPropertyTable("PropImpostorSettings"))
            {
                UI::PropertyLabel("Octahedral Impostor");
                bool useImpostor = proto.impostorDistance > 0.0f;
                if (ImGui::Checkbox("##PropImpostor", &useImpostor))
                {
                    proto.impostorDistance = useImpostor ? std::min(65.0f, proto.maxDistance * 0.65f) : 0.0f;
                    changed = true;
                }
                if (useImpostor)
                {
                    UI::PropertyLabel("Impostor Start");
                    changed |= ImGui::DragFloat("##PropImpostorStart", &proto.impostorDistance, 0.5f, 1.0f,
                        proto.maxDistance, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
                    if (proto.impostorDistance >= proto.maxDistance)
                        ImGui::TextWrapped("Set start below Max Distance.");
                    UI::PropertyLabel("Quality");
                    changed |= ImGui::Combo("##ImpostorQuality", &proto.impostorQuality, "Low\0Medium\0High\0Ultra\0");
                    UI::PropertyLabel("Parallax Correction");
                    changed |= ImGui::Checkbox("##impostorParallax", &proto.impostorParallax);
                    UI::PropertyLabel("Per-Pixel Depth");
                    changed |= ImGui::Checkbox("##impostorPixelDepth", &proto.impostorPixelDepth);
                    const auto& preset = rv::Impostors::presets[proto.impostorQuality];
                    UI::PropertyLabel("Atlas");
                    ImGui::Text("%d px / %d views", preset.side, preset.grid * preset.grid);
                    UI::PropertyLabel("Estimated VRAM");
                    ImGui::Text("%d MiB / %d MiB", preset.mib, rv::Impostors::budgetMiB);
                }
                UI::EndPropertyTable();
            }
            if (proto.impostorDistance > 0.0f)
                ImGui::TextWrapped("4-view blending. Leave both effects off for faster rendering. Matching assets share an atlas. The cache uses up to 128 MiB. If full, props keep their mesh LODs.");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Physics"))
        {
            if (UI::BeginPropertyTable("PropPhysics"))
            {
                static const char* kColliderModes[] = { "None", "Capsule", "Prefab Colliders" };
                int colModeIdx = std::clamp(static_cast<int>(proto.colliderMode), 0, 2);
                UI::PropertyLabel("Collider Mode");
                if (ImGui::Combo("##PropColMode", &colModeIdx, kColliderModes, IM_ARRAYSIZE(kColliderModes)))
                {
                    proto.colliderMode = static_cast<TerrainTreeColliderMode>(colModeIdx);
                    proto.hasCollider = (proto.colliderMode != TerrainTreeColliderMode::None);
                    changed = true;
                }

                if (proto.colliderMode == TerrainTreeColliderMode::Capsule)
                {
                    UI::PropertyLabel("Collider Radius");
                    changed |= ImGui::DragFloat("##PropColRad", &proto.colliderRadius, 0.02f, 0.05f, 20.0f, "%.2f m");

                    UI::PropertyLabel("Collider Half Height");
                    changed |= ImGui::DragFloat("##PropColHH", &proto.colliderHalfHeight, 0.05f, 0.05f, 50.0f, "%.2f m");

                    UI::PropertyLabel("Collider Offset");
                    changed |= ImGui::DragFloat3("##PropColOff", &proto.colliderOffset.x, 0.05f, -50.0f, 50.0f, "%.2f");
                }
                else if (proto.colliderMode == TerrainTreeColliderMode::PrefabColliders && !proto.prefabUUID.IsValid())
                {
                    UI::PropertyLabel("Prefab Status");
                    ImGui::TextDisabled("Assign a prefab in Source.");
                }

                UI::PropertyLabel("NavMesh Obstacle");
                changed |= ImGui::Checkbox("##PropNav", &proto.affectNavMesh);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Generate"))
        {
            TerrainDistributionUI::DrawProps(scene, asset, static_cast<size_t>(selected));
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (changed)
    {
        const bool sourceChanged = previous.prefabUUID != proto.prefabUUID ||
            previous.meshUUID != proto.meshUUID || previous.materialUUID != proto.materialUUID;
        const bool transformChanged = previous.yOffset != proto.yOffset || previous.yScale != proto.yScale ||
            previous.minScale != proto.minScale || previous.maxScale != proto.maxScale ||
            previous.scaleRandomness != proto.scaleRandomness || previous.rotationRandomness != proto.rotationRandomness ||
            previous.fullRotation != proto.fullRotation || previous.tiltRandomness != proto.tiltRandomness ||
            previous.alignToNormal != proto.alignToNormal;
        const bool colliderChanged = previous.colliderMode != proto.colliderMode ||
            previous.colliderRadius != proto.colliderRadius || previous.colliderHalfHeight != proto.colliderHalfHeight ||
            previous.colliderOffset != proto.colliderOffset;
        if (sourceChanged)
        {
            asset.RebuildDependencies();
            if (previous.prefabUUID != proto.prefabUUID)
                asset.MarkTreeSourcesDirty();
            else
                asset.MarkTreeMaterialsDirty();
        }
        else
        {
            asset.SetAssetDirty(true);
            if (transformChanged)
                asset.MarkTreeTransformDirty(selected);
            else if (previous.groundBlend != proto.groundBlend || previous.groundBlendHeight != proto.groundBlendHeight ||
                     previous.groundBlendDistance != proto.groundBlendDistance ||
                     previous.groundBlendAlbedoOnly != proto.groundBlendAlbedoOnly ||
                     previous.impostorDistance != proto.impostorDistance ||
                     previous.impostorQuality != proto.impostorQuality ||
                     previous.impostorParallax != proto.impostorParallax ||
                     previous.impostorPixelDepth != proto.impostorPixelDepth ||
                     previous.maxDistance != proto.maxDistance || previous.castShadows != proto.castShadows)
                asset.MarkTreeAppearanceDirty();

            if (colliderChanged || (transformChanged && proto.hasCollider))
            {
                if (pendingPhysicsAsset != asset.GetUUID() || pendingPhysicsPrototype != static_cast<size_t>(selected))
                    CommitPendingPropPhysics();
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
                {
                    pendingPhysicsAsset = asset.GetUUID();
                    pendingPhysicsPrototype = static_cast<size_t>(selected);
                }
                else
                    asset.MarkTreePhysicsDirty(selected);
            }
        }
        scene.SetDirty(true);
    }
}

}
