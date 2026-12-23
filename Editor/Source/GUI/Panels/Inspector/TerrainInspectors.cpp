#include "editorpch.h"
#include "TerrainInspectors.h"
#include "GUI/Panels/Terrain/TerrainBrushController.h"
#include "../TerrainPanel.h"
#include "InspectorUIUtils.h"
#include "ImGui/imgui.h"
#include "Core/ProjectManager.h"
#include "EditorUtils.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Asset/Types/TerrainAsset.h"
#include "AssetImporters/TerrainSerializer.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <unordered_set>

namespace rv {

namespace {
void DrawTerrainSettings(Scene& scene, TerrainComponent& comp)
{
    bool changed = false;
    if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen) &&
        UI::BeginPropertyTable("TerrainRenderProps"))
    {
        UI::PropertyLabel("Shading Mode");
        int mode = comp.shadingMode == ShadingMode::Toon ? 1 : 0;
        if (ImGui::Combo("##TerrainShading", &mode, "PBR\0Toon\0"))
        {
            comp.shadingMode = mode == 1 ? ShadingMode::Toon : ShadingMode::Lit;
            changed = true;
        }
        if (comp.shadingMode == ShadingMode::Toon)
        {
            constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
            UI::PropertyLabel("Shadow Tint");
            changed |= ImGui::ColorEdit3("##TerrainShadeColor", &comp.toonShadeColor.x, ImGuiColorEditFlags_DisplayRGB);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Multiplies the terrain texture in shade. Equal RGB values keep its original hue.");
            UI::PropertyLabel("Light Steps");
            changed |= ImGui::SliderInt("##TerrainSteps", &comp.toonLightSteps, 2, 5, "%d", clamp);
            UI::PropertyLabel("Shadow Threshold");
            changed |= ImGui::SliderFloat("##TerrainThreshold", &comp.toonThreshold, -1.0f, 1.0f, "%.2f", clamp);
            UI::PropertyLabel("Shadow Softness");
            changed |= ImGui::SliderFloat("##TerrainSmoothness", &comp.toonSmoothness, 0.001f, 0.5f, "%.3f", clamp);
            UI::PropertyLabel("Ambient Strength");
            changed |= ImGui::SliderFloat("##TerrainAmbient", &comp.toonAmbientStrength, 0.0f, 2.0f, "%.2f", clamp);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Scales sky irradiance with IBL enabled, or Environment ambient light otherwise. Zero disables both.");
            UI::PropertyLabel("Specular Strength");
            changed |= ImGui::SliderFloat("##TerrainSpecular", &comp.toonSpecularStrength, 0.0f, 1.0f, "%.2f", clamp);
            UI::PropertyLabel("Normal Map Strength");
            changed |= ImGui::SliderFloat("##TerrainNormals", &comp.toonNormalStrength, 0.0f, 1.0f, "%.2f", clamp);
        }

        UI::PropertyLabel("LOD Distance Scale");
        changed |= ImGui::SliderFloat("##LODDistScale", &comp.lodDistanceMultiplier, 0.25f, 4.0f, "%.2f");

        UI::PropertyLabel("Max CDLOD Levels");
        changed |= ImGui::SliderInt("##MaxLODLevels", &comp.maxLODLevels, 1, 8);

        UI::PropertyLabel("Macro Anti-Tiling");
        changed |= ImGui::SliderFloat("##AntiTile", &comp.antiTilingStrength, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Triplanar Slope Start");
        changed |= ImGui::SliderFloat("##TriSlope", &comp.triplanarSlopeThreshold, 0.05f, 0.95f, "%.2f");

        UI::PropertyLabel("Cast Shadows");
        changed |= ImGui::Checkbox("##TerrainCastShad", &comp.castShadows);

        UI::PropertyLabel("Receive Shadows");
        changed |= ImGui::Checkbox("##TerrainRecvShad", &comp.receiveShadows);

        UI::EndPropertyTable();
    }

    if (ImGui::CollapsingHeader("Vegetation & Wind", ImGuiTreeNodeFlags_DefaultOpen) &&
        UI::BeginPropertyTable("TerrainVegetationProps"))
    {
        UI::PropertyLabel("Draw Folliage");
        changed |= ImGui::Checkbox("##TerrainDrawFolliage", &comp.drawGrass);

        UI::PropertyLabel("Draw Props");
        changed |= ImGui::Checkbox("##TerrainDrawProps", &comp.drawTrees);

        const char* shadowCascadeOptions[] = { "Disabled", "Cascade 0", "Cascade 0 - 1", "Cascade 0 - 2", "Cascade 0 - 3" };
        if (comp.castShadows && comp.drawTrees)
        {
            UI::PropertyLabel("Prop Shadow Cascade");
            int propIdx = std::clamp(comp.propShadowMaxCascade + 1, 0, MaxShadowCascades);
            if (ImGui::Combo("##TerrainPropShadowCascade", &propIdx, shadowCascadeOptions, MaxShadowCascades + 1))
            {
                comp.propShadowMaxCascade = propIdx - 1;
                changed = true;
            }
        }

        if (comp.castShadows && comp.drawGrass)
        {
            UI::PropertyLabel("Folliage Shadow Cascade");
            int folliageIdx = std::clamp(comp.foliageShadowMaxCascade + 1, 0, MaxShadowCascades);
            if (ImGui::Combo("##TerrainFolliageShadowCascade", &folliageIdx, shadowCascadeOptions, MaxShadowCascades + 1))
            {
                comp.foliageShadowMaxCascade = folliageIdx - 1;
                changed = true;
            }
        }

        UI::PropertyLabel("Wind Direction");
        changed |= ImGui::SliderFloat("##WindDir", &comp.windDirectionDeg, 0.0f, 360.0f, "%.0f deg");

        UI::PropertyLabel("Wind Multiplier");
        changed |= ImGui::SliderFloat("##WindMult", &comp.globalWindMultiplier, 0.0f, 4.0f, "%.2f");

        UI::EndPropertyTable();
    }

    if (changed)
        scene.SetDirty(true);
}

void DrawCollisionFilterUI(Physics::CollisionFilter& filter, bool& outChanged)
{
    auto DrawBitGrid = [&](const char* headerTitle, uint32_t& bitField)
    {
        ImGui::TextDisabled("%s", headerTitle);
        float btnSize = (ImGui::GetContentRegionAvail().x - (7.0f * 4.0f)) / 8.0f;
        btnSize = std::max(btnSize, 18.0f);

        auto activeProj = ProjectManager::GetActiveProject();
        for (int i = 0; i < 32; ++i)
        {
            bool active = (bitField & (1u << i)) != 0;
            if (active)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62f, 0.56f, 0.80f, 0.85f));
            else
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.17f, 0.17f, 0.23f, 0.60f));

            ImGui::PushID(i);
            if (ImGui::Button(std::to_string(i + 1).c_str(), ImVec2(btnSize, btnSize)))
            {
                if (active) bitField &= ~(1u << i);
                else bitField |= (1u << i);
                outChanged = true;
            }
            if (ImGui::IsItemHovered())
            {
                std::string layerName;
                if (activeProj)
                    layerName = activeProj->GetSettings().GetPhysicsLayerNameByBit(i);
                if (!layerName.empty())
                    ImGui::SetTooltip("Layer %d: %s", i + 1, layerName.c_str());
                else
                    ImGui::SetTooltip("Layer %d", i + 1);
            }
            ImGui::PopID();
            ImGui::PopStyleColor();

            if ((i % 8) != 7)
                ImGui::SameLine(0.0f, 4.0f);
        }
    };

    ImGui::PushID("TerrainColFilter");
    DrawBitGrid("Collision Layer", filter.layer);
    ImGui::Spacing();
    DrawBitGrid("Collision Mask", filter.mask);
    ImGui::PopID();
}

} // namespace

Entity TerrainInspectors::CreateTerrainEntityWithNewAsset(Scene& scene, const glm::vec3& position)
{
    auto& assetReg = AssetManager::Get().GetRegistry();
    std::filesystem::path terrainDir = ProjectManager::IsProjectLoaded()
        ? (ProjectManager::GetAssetDirectory() / "Terrains")
        : (assetReg.GetAssetDir().empty() ? std::filesystem::current_path() : (assetReg.GetAssetDir() / "Terrains"));

    std::filesystem::path assetPath = TerrainBrushController::MakeUniqueTerrainPath(terrainDir, "NewTerrain");
    Ref<TerrainAsset> asset = TerrainSerializer::CreateNew(assetPath, assetReg);
    if (asset)
    {
        assetReg.RegisterPath(asset->GetUUID(), assetPath);
        if (!assetReg.GetAssetDir().empty())
            assetReg.Scan(assetReg.GetAssetDir());
        EditorUtils::ClearAssetFileNameCache();
    }

    Entity entity = scene.CreateEntity("Terrain");
    entity.GetComponent<TransformComponent>().SetPosition(position);
    auto& terrainComp = entity.AddComponent<TerrainComponent>();
    if (asset)
        terrainComp.SetTerrainAsset(asset->GetUUID());
    entity.AddComponent<TerrainColliderComponent>();
    return entity;
}

bool TerrainInspectors::SaveDirtyTerrainAssets(Scene& scene)
{
    bool allOk = true;
    std::unordered_set<AssetUUID> visited;
    auto view = scene.GetRegistry().view<TerrainComponent>();
    for (auto e : view)
    {
        const auto& tc = view.get<TerrainComponent>(e);
        if (!tc.terrainAssetUUID.IsValid() || !visited.insert(tc.terrainAssetUUID).second)
            continue;

        auto asset = tc.GetTerrainAsset();
        if (asset && asset->IsAssetDirty())
        {
            if (!TerrainBrushController::SaveSingleTerrainAsset(asset))
                allOk = false;
        }
    }
    return allOk;
}

void TerrainInspectors::Draw(Scene& scene, entt::entity selectedEntity, TerrainPanel& terrainPanel)
{
    entt::registry& registry = scene.GetRegistry();

    UI::DrawComponent<TerrainComponent>("Terrain", registry, selectedEntity, [&](TerrainComponent& comp)
    {
        if (ImGui::Button("Open Terrain Panel", ImVec2(-FLT_MIN, 24.0f)))
            terrainPanel.OpenForTerrain(registry.get<UUIDComponent>(selectedEntity).uuid);

        ImGui::Spacing();
        ImGui::TextUnformatted("Settings");
        std::string currentTerrainLabel = TerrainBrushController::FormatAssetSlotName(comp.terrainAssetUUID, "");
        UI::DrawFullWidthAssetDropSlot("Drop Terrain Asset (.rterrain)", currentTerrainLabel, [&](const std::string& pathStr) {
            std::string lower = pathStr;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.ends_with(".rterrain"))
            {
                AssetUUID uuid = TerrainBrushController::ResolveAssetUUIDFromPath(pathStr);
                if (uuid.IsValid() && uuid != comp.terrainAssetUUID)
                {
                    comp.SetTerrainAsset(uuid);
                    scene.SetDirty(true);
                }
            }
        });

        if (ImGui::Button("New Terrain Asset", ImVec2(-FLT_MIN, 24.0f)))
        {
            auto& assetReg = AssetManager::Get().GetRegistry();
            std::filesystem::path terrainDir = ProjectManager::IsProjectLoaded()
                ? (ProjectManager::GetAssetDirectory() / "Terrains")
                : (assetReg.GetAssetDir().empty() ? std::filesystem::current_path() : (assetReg.GetAssetDir() / "Terrains"));
            std::filesystem::path newPath = TerrainBrushController::MakeUniqueTerrainPath(terrainDir, "Terrain");
            Ref<TerrainAsset> created = TerrainSerializer::CreateNew(newPath, assetReg);
            if (created)
            {
                assetReg.RegisterPath(created->GetUUID(), newPath);
                if (!assetReg.GetAssetDir().empty())
                    assetReg.Scan(assetReg.GetAssetDir());
                EditorUtils::ClearAssetFileNameCache();
                comp.SetTerrainAsset(created->GetUUID());
                scene.SetDirty(true);
            }
        }

        ImGui::Spacing();
        DrawTerrainSettings(scene, comp);
    });

    UI::DrawComponent<TerrainColliderComponent>("Terrain Collider", registry, selectedEntity, [](TerrainColliderComponent& col)
    {
        bool changed = false;
        if (UI::BeginPropertyTable("TerrainColliderTable"))
        {
            UI::PropertyLabel("Friction");
            changed |= ImGui::SliderFloat("##TCFriction", &col.friction, 0.0f, 1.5f, "%.2f");

            UI::PropertyLabel("Restitution");
            changed |= ImGui::SliderFloat("##TCRestitution", &col.restitution, 0.0f, 1.0f, "%.2f");

            UI::PropertyLabel("Prop Colliders");
            changed |= ImGui::Checkbox("##TCProps", &col.includeTreeColliders);

            UI::EndPropertyTable();
        }

        if (ImGui::CollapsingHeader("Collision Filter"))
            DrawCollisionFilterUI(col.collisionFilter, changed);

        if (changed)
            col.SetDirty();
    });
}
} // namespace rv


