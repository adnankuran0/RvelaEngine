#include "editorpch.h"
#include "TerrainFolliageTool.h"
#include "TerrainDistributionTool.h"
#include "TerrainBrushController.h"
#include "InspectorUIUtils.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include "Asset/AssetManager.h"
#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace rv {
void TerrainFolliageTool::ApplyFolliageDab(TerrainAsset& asset,
                   const glm::vec3& centerLocal,
                   float localRadius,
                   float dt,
                   bool shiftDown)
{
    const uint32_t res = asset.GetGrassResolution();
    if (res == 0 || asset.GetGrassPrototypes().empty() || localRadius <= 1e-4f)
        return;

    const size_t protoIdx = std::min(static_cast<size_t>(std::max(0, TerrainBrushController::GetToolState().selectedFolliageProto)),
                                     asset.GetGrassPrototypes().size() - 1);

    const BrushDabSampler sampler = TerrainBrushController::MakeBrushDabSampler(localRadius);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    auto& density = asset.GetGrassDensityMapMutable(protoIdx);
    const float desired = shiftDown ? 0.0f : TerrainBrushController::GetToolState().folliageTargetDensity;

    for (uint32_t z = minZ; z <= maxZ; ++z)
    {
        float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = minX; x <= maxX; ++x)
        {
            float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            glm::vec2 p = asset.UVToLocalXZ(u, v);
            float w = sampler.Sample(p.x - centerLocal.x, p.y - centerLocal.z);
            if (w <= 0.0f)
                continue;

            size_t idx = static_cast<size_t>(z) * res + x;
            float cur = static_cast<float>(density[idx]) / 255.0f;
            float alpha = std::clamp(w * TerrainBrushController::GetToolState().brushStrength * dt * 12.0f, 0.0f, 1.0f);
            float next = glm::mix(cur, desired, alpha);
            density[idx] = static_cast<uint8_t>(std::clamp(std::round(next * 255.0f), 0.0f, 255.0f));
        }
    }

    asset.MarkGrassDirty();
    TerrainBrushController::GetActiveStroke().folliageRect.Expand(minX, minZ, maxX, maxZ);
}

void TerrainFolliageTool::ApplyPropDab(TerrainAsset& asset,
                  const glm::vec3& centerLocal,
                  float localRadius,
                  bool shiftDown)
{
    if (asset.GetTreePrototypes().empty() || localRadius <= 1e-4f)
        return;

    const uint32_t protoIdx = static_cast<uint32_t>(std::clamp(
        TerrainBrushController::GetToolState().selectedPropProto, 0, static_cast<int>(asset.GetTreePrototypes().size()) - 1));
    const auto& proto = asset.GetTreePrototypes()[protoIdx];

    auto& instances = asset.GetTreeInstancesMutable();
    const float radiusSq = localRadius * localRadius;

    if (shiftDown)
    {
        size_t beforeCount = instances.size();
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            glm::vec2 instXZ = asset.UVToLocalXZ(inst.normalizedXZ.x, inst.normalizedXZ.y);
            glm::vec2 d = instXZ - glm::vec2(centerLocal.x, centerLocal.z);
            return glm::dot(d, d) <= radiusSq;
        }), instances.end());

        if (instances.size() != beforeCount)
        {
            asset.MarkTreesDirty();
            TerrainBrushController::GetActiveStroke().propsModified = true;
        }
        return;
    }

    std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
    const float minSpacingSq = TerrainBrushController::GetToolState().propMinSpacing * TerrainBrushController::GetToolState().propMinSpacing;
    const int attempts = std::max(1, TerrainBrushController::GetToolState().propBrushDensity);
    bool addedAny = false;

    for (int i = 0; i < attempts; ++i)
    {
        float r = std::sqrt(unitDist(TerrainBrushController::GetRng())) * localRadius;
        float angle = unitDist(TerrainBrushController::GetRng()) * 6.28318530718f;
        glm::vec2 candidateXZ(centerLocal.x + std::cos(angle) * r,
                              centerLocal.z + std::sin(angle) * r);

        glm::vec2 uv = asset.LocalXZToUV(candidateXZ.x, candidateXZ.y);
        if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
            continue;
        if (asset.IsHoleAtUV(uv.x, uv.y))
            continue;

        bool tooClose = false;
        for (const auto& existing : instances)
        {
            glm::vec2 exXZ = asset.UVToLocalXZ(existing.normalizedXZ.x, existing.normalizedXZ.y);
            glm::vec2 diff = exXZ - candidateXZ;
            if (glm::dot(diff, diff) < minSpacingSq)
            {
                tooClose = true;
                break;
            }
        }
        if (tooClose)
            continue;

        TerrainTreeInstance inst;
        inst.normalizedXZ = uv;
        inst.prototypeIndex = protoIdx;
        const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
        inst.rotationY = (rotRand > 0.001f) ? (unitDist(TerrainBrushController::GetRng()) * 6.28318530718f * rotRand) : 0.0f;
        const float minS = std::min(proto.minScale, proto.maxScale);
        const float maxS = std::max(proto.minScale, proto.maxScale);
        const float midS = 0.5f * (minS + maxS);
        const float sampledS = glm::mix(minS, maxS, unitDist(TerrainBrushController::GetRng()));
        inst.scale = glm::mix(midS, sampledS, std::clamp(proto.scaleRandomness, 0.0f, 1.0f));
        inst.verticalOffset = 0.0f;

        instances.push_back(inst);
        addedAny = true;
    }

    if (addedAny)
    {
        asset.MarkTreesDirty();
        TerrainBrushController::GetActiveStroke().propsModified = true;
    }
}

namespace {

template<typename Prototypes>
void DrawPrototypePicker(const Prototypes& prototypes, int& selected)
{
    selected = std::clamp(selected, 0, static_cast<int>(prototypes.size()) - 1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##Prototype", prototypes[selected].name.c_str()))
    {
        for (int i = 0; i < static_cast<int>(prototypes.size()); ++i)
        {
            ImGui::PushID(i);
            if (ImGui::Selectable(prototypes[i].name.c_str(), selected == i))
                selected = i;
            if (selected == i)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}

}

void TerrainFolliageTool::DrawFolliageBrush()
{
    TerrainBrushController::DrawCommonBrushSettings();

    if (UI::BeginPropertyTable("FolliageBrushExtra"))
    {
        UI::PropertyLabel("Target Density");
        ImGui::DragFloat("##FolliageTargetD", &TerrainBrushController::GetToolState().folliageTargetDensity, 0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        UI::EndPropertyTable();
    }
    TerrainBrushController::DrawBrushMask();
}

void TerrainFolliageTool::DrawFolliagePrototypes(Scene& scene, TerrainAsset& asset)
{
    const auto& protos = asset.GetGrassPrototypes();
    ImGui::BeginDisabled(protos.size() >= MAX_TERRAIN_GRASS_PROTOTYPES);
    if (ImGui::Button("Add"))
    {
        TerrainGrassPrototype proto;
        proto.name = "Folliage " + std::to_string(protos.size());
        TerrainBrushController::GetToolState().selectedFolliageProto = static_cast<int>(asset.AddGrassPrototype(proto));
        scene.SetDirty(true);
    }
    ImGui::EndDisabled();

    if (protos.empty())
    {
        ImGui::TextWrapped("No folliage prototypes added yet.");
        return;
    }

    auto& selected = TerrainBrushController::GetToolState().selectedFolliageProto;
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
    DrawPrototypePicker(protos, selected);

    if (fillPrototype)
    {
        const uint32_t res = asset.GetGrassResolution();
        if (res > 0)
        {
            TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
            auto before = asset.GetGrassDensityMap(TerrainBrushController::GetToolState().selectedFolliageProto);
            auto& dst = asset.GetGrassDensityMapMutable(TerrainBrushController::GetToolState().selectedFolliageProto);
            uint8_t fillVal = static_cast<uint8_t>(std::clamp(std::round(TerrainBrushController::GetToolState().folliageTargetDensity * 255.0f), 0.0f, 255.0f));
            std::fill(dst.begin(), dst.end(), fillVal);
            asset.MarkGrassDirty();

            CommandHistory::Get().Execute(std::make_unique<TerrainFolliageStrokeCommand>(
                asset.GetUUID(), static_cast<size_t>(TerrainBrushController::GetToolState().selectedFolliageProto), fullRect,
                std::move(before), dst, "Fill Folliage Prototype"));
            scene.SetDirty(true);
        }
    }
    if (removePrototype)
    {
        asset.RemoveGrassPrototype(static_cast<size_t>(TerrainBrushController::GetToolState().selectedFolliageProto));
        TerrainBrushController::GetToolState().selectedFolliageProto = std::max(0, TerrainBrushController::GetToolState().selectedFolliageProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    TerrainGrassPrototype& proto = asset.GetGrassPrototypeMutable(selected);
    bool changed = false;
    if (ImGui::BeginTabBar("FolliagePrototype", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        if (ImGui::BeginTabItem("Source"))
        {
            if (UI::BeginPropertyTable("FolliageSource"))
            {
                UI::PropertyLabel("Name");
                char nameBuf[64]{};
                std::snprintf(nameBuf, sizeof(nameBuf), "%s", proto.name.c_str());
                if (ImGui::InputText("##FolliageName", nameBuf, sizeof(nameBuf)))
                {
                    proto.name = nameBuf;
                    changed = true;
                }

                UI::PropertyLabel("Mesh");
                changed |= TerrainBrushController::DrawAssetDropField("FolliageMesh", proto.meshUUID, "Crossed Blades", TerrainBrushController::IsMeshAssetPath);

                UI::PropertyLabel("Albedo Texture");
                changed |= TerrainBrushController::DrawAssetDropField("FolliageTex", proto.albedoTextureUUID, "Drop Albedo", TerrainBrushController::IsTextureAssetPath);

                UI::PropertyLabel("Material");
                changed |= TerrainBrushController::DrawAssetDropField("FolliageMat", proto.materialUUID, "Folliage Shader", TerrainBrushController::IsMaterialAssetPath);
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

                UI::PropertyLabel("Wind Strength");
                changed |= ImGui::SliderFloat("##FolliageWindStr", &proto.windStrength, 0.0f, 2.5f, "%.2f");

                UI::PropertyLabel("Wind Speed");
                changed |= ImGui::SliderFloat("##FolliageWindSpd", &proto.windSpeed, 0.0f, 8.0f, "%.2f");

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

                UI::PropertyLabel("Position Jitter");
                changed |= ImGui::SliderFloat("##FolliageJitter", &proto.positionJitter, 0.0f, 1.5f, "%.2f");

                UI::PropertyLabel("Rotation Randomness");
                changed |= ImGui::SliderFloat("##FolliageRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Tilt Randomness");
                changed |= ImGui::SliderFloat("##FolliageTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Density (per m2)");
                changed |= ImGui::SliderFloat("##FolliageDensityMult", &proto.densityMultiplier, 0.1f, 12.0f, "%.2f");

                UI::PropertyLabel("Max Distance");
                changed |= ImGui::SliderFloat("##FolliageMaxDist", &proto.maxDistance, 10.0f, 400.0f, "%.0f m");

                UI::PropertyLabel("Fade Range");
                changed |= ImGui::SliderFloat("##FolliageFade", &proto.fadeRange, 1.0f, 100.0f, "%.1f m");

                UI::PropertyLabel("Slope Range (deg)");
                changed |= ImGui::DragFloatRange2("##FolliageSlope", &proto.minSlopeDeg, &proto.maxSlopeDeg, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

                UI::PropertyLabel("Align To Normal");
                changed |= ImGui::Checkbox("##FolliageAlign", &proto.alignToNormal);
                UI::EndPropertyTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Generate"))
        {
            TerrainDistributionTool::DrawFolliage(scene, asset, static_cast<size_t>(selected));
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

void TerrainFolliageTool::DrawPropBrush()
{
    if (UI::BeginPropertyTable("PropBrushTable"))
    {
        UI::PropertyLabel("Radius");
        ImGui::DragFloat("##PropBrushRadius", &TerrainBrushController::GetToolState().brushRadius, 0.25f, 0.5f, 150.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Instances");
        ImGui::DragInt("##PropBrushCount", &TerrainBrushController::GetToolState().propBrushDensity, 0.15f, 1, 25, "%d", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Min Spacing");
        ImGui::DragFloat("##PropSpacing", &TerrainBrushController::GetToolState().propMinSpacing, 0.05f, 0.2f, 30.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Stroke Spacing");
        ImGui::DragFloat("##PropStrokeSpacing", &TerrainBrushController::GetToolState().brushSpacing, 0.01f, 0.05f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        UI::EndPropertyTable();
    }
    ImGui::TextWrapped("Hold Shift while brushing to erase props.");
}

void TerrainFolliageTool::DrawPropPrototypes(Scene& scene, TerrainAsset& asset)
{
    auto& protos = asset.GetTreePrototypesMutable();
    ImGui::BeginDisabled(protos.size() >= MAX_TERRAIN_TREE_PROTOTYPES);
    if (ImGui::Button("Add"))
    {
        TerrainTreePrototype proto;
        proto.name = "Prop " + std::to_string(protos.size());
        TerrainBrushController::GetToolState().selectedPropProto = static_cast<int>(asset.AddTreePrototype(proto));
        scene.SetDirty(true);
    }
    ImGui::EndDisabled();

    if (protos.empty())
    {
        ImGui::TextWrapped("No prop prototypes added yet.");
        return;
    }

    auto& selected = TerrainBrushController::GetToolState().selectedPropProto;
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
    DrawPrototypePicker(protos, selected);
    TerrainTreePrototype& proto = protos[selected];
    ImGui::TextDisabled("%zu props placed", asset.GetTreeInstances().size());

    if (clearInstances)
    {
        auto before = asset.GetTreeInstances();
        auto& instances = asset.GetTreeInstancesMutable();
        const uint32_t targetIdx = static_cast<uint32_t>(TerrainBrushController::GetToolState().selectedPropProto);
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            return inst.prototypeIndex == targetIdx;
        }), instances.end());
        if (instances.size() != before.size())
        {
            asset.MarkTreesDirty();
            CommandHistory::Get().Execute(std::make_unique<TerrainPropStrokeCommand>(
                asset.GetUUID(), std::move(before), instances, "Clear Prop Prototype Instances"));
            scene.SetDirty(true);
        }
    }
    if (removePrototype)
    {
        asset.RemoveTreePrototype(static_cast<size_t>(TerrainBrushController::GetToolState().selectedPropProto));
        TerrainBrushController::GetToolState().selectedPropProto = std::max(0, TerrainBrushController::GetToolState().selectedPropProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    if (rerandomize)
    {
        auto before = asset.GetTreeInstances();
        auto& instances = asset.GetTreeInstancesMutable();
        const uint32_t targetIdx = static_cast<uint32_t>(TerrainBrushController::GetToolState().selectedPropProto);
        std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
        const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
        const float minS = std::min(proto.minScale, proto.maxScale);
        const float maxS = std::max(proto.minScale, proto.maxScale);
        const float midS = 0.5f * (minS + maxS);
        const float scaleRand = std::clamp(proto.scaleRandomness, 0.0f, 1.0f);

        bool anyUpdated = false;
        for (auto& inst : instances)
        {
            if (inst.prototypeIndex != targetIdx)
                continue;
            inst.rotationY = (rotRand > 0.001f) ? (unitDist(TerrainBrushController::GetRng()) * 6.28318530718f * rotRand) : 0.0f;
            const float sampledS = glm::mix(minS, maxS, unitDist(TerrainBrushController::GetRng()));
            inst.scale = glm::mix(midS, sampledS, scaleRand);
            anyUpdated = true;
        }
        if (anyUpdated)
        {
            asset.MarkTreesDirty();
            CommandHistory::Get().Execute(std::make_unique<TerrainPropStrokeCommand>(
                asset.GetUUID(), std::move(before), instances, "Re-randomize Placed Props"));
            scene.SetDirty(true);
        }
    }

    bool changed = false;
    if (ImGui::BeginTabBar("PropPrototype", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        if (ImGui::BeginTabItem("Source"))
        {
            if (UI::BeginPropertyTable("PropSource"))
            {
                UI::PropertyLabel("Name");
                char nameBuf[64]{};
                std::snprintf(nameBuf, sizeof(nameBuf), "%s", proto.name.c_str());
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
                UI::PropertyLabel("Scale Range");
                changed |= ImGui::DragFloatRange2("##PropScale", &proto.minScale, &proto.maxScale, 0.02f, 0.05f, 20.0f, "%.2f", "%.2f");

                UI::PropertyLabel("Scale Randomness");
                changed |= ImGui::SliderFloat("##PropScaleRand", &proto.scaleRandomness, 0.0f, 1.0f, "%.2f");

                UI::PropertyLabel("Rotation Randomness");
                if (ImGui::SliderFloat("##PropRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f"))
                {
                    proto.randomYaw = (proto.rotationRandomness > 0.001f);
                    changed = true;
                }

                UI::PropertyLabel("Tilt Randomness");
                changed |= ImGui::SliderFloat("##PropTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");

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
            TerrainDistributionTool::DrawProps(scene, asset, static_cast<size_t>(selected));
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (changed)
    {
        asset.RebuildDependencies();
        asset.MarkTreesDirty();
        scene.SetDirty(true);
    }
}

} // namespace rv

