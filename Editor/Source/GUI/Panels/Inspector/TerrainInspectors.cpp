#include "editorpch.h"
#include "TerrainInspectors.h"
#include "TerrainBrushController.h"
#include "TerrainSculptTool.h"
#include "TerrainPaintTool.h"
#include "TerrainFoliageTool.h"
#include "InspectorUIUtils.h"
#include "ImGui/imgui.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "EditorUtils.h"
#include "GUI/EditorFileDialog.h"
#include "GUI/EditorToast.h"
#include "GUI/Style.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Asset/Types/TerrainAsset.h"
#include "AssetImporters/TerrainSerializer.h"
#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Scene/Components/TransformComponent.h"
#include <algorithm>
#include <filesystem>
#include <unordered_set>

namespace rv {

namespace {
void DrawSettingsTab(Scene& scene, TerrainComponent& comp, const Ref<TerrainAsset>& assetPtr)
{
    TerrainAsset& asset = *assetPtr;
    ImGui::Spacing();
    ImGui::TextDisabled("Dimensions & Grid Resolution");

    if (UI::BeginPropertyTable("TerrainDimsTable"))
    {
        float dims[3] = { asset.GetWorldWidth(), asset.GetWorldLength(), asset.GetMaxHeight() };
        UI::PropertyLabel("World Width (X)");
        bool dimChanged = ImGui::DragFloat("##WorldW", &dims[0], 1.0f, 4.0f, 16384.0f, "%.1f m");

        UI::PropertyLabel("World Length (Z)");
        dimChanged |= ImGui::DragFloat("##WorldL", &dims[1], 1.0f, 4.0f, 16384.0f, "%.1f m");

        UI::PropertyLabel("Max Height (Y)");
        dimChanged |= ImGui::DragFloat("##MaxH", &dims[2], 0.5f, 1.0f, 4096.0f, "%.1f m");

        if (dimChanged)
        {
            asset.SetDimensions(dims[0], dims[1], dims[2]);
            scene.SetDirty(true);
        }

        const uint32_t heightChoices[] = { 65, 129, 257, 513, 1025, 2049, 4097 };
        const char* heightLabels[] = { "65 x 65", "129 x 129", "257 x 257", "513 x 513", "1025 x 1025", "2049 x 2049", "4097 x 4097" };
        int curHeightIdx = 3;
        for (int i = 0; i < 7; ++i)
        {
            if (asset.GetHeightResolution() == heightChoices[i])
                curHeightIdx = i;
        }
        UI::PropertyLabel("Heightmap Resolution");
        if (ImGui::Combo("##HeightResCombo", &curHeightIdx, heightLabels, 7))
        {
            asset.ResizeHeightmap(heightChoices[curHeightIdx]);
            scene.SetDirty(true);
        }

        const uint32_t mapChoices[] = { 64, 128, 256, 512, 1024, 2048 };
        const char* mapLabels[] = { "64 x 64", "128 x 128", "256 x 256", "512 x 512", "1024 x 1024", "2048 x 2048" };
        int curSplatIdx = 3;
        int curGrassIdx = 3;
        for (int i = 0; i < 6; ++i)
        {
            if (asset.GetSplatResolution() == mapChoices[i])
                curSplatIdx = i;
            if (asset.GetGrassResolution() == mapChoices[i])
                curGrassIdx = i;
        }

        UI::PropertyLabel("Splatmap Resolution");
        if (ImGui::Combo("##SplatResCombo", &curSplatIdx, mapLabels, 6))
        {
            asset.ResizeSplatmaps(mapChoices[curSplatIdx]);
            scene.SetDirty(true);
        }

        UI::PropertyLabel("Grass Map Resolution");
        if (ImGui::Combo("##GrassResCombo", &curGrassIdx, mapLabels, 6))
        {
            asset.ResizeGrassMaps(mapChoices[curGrassIdx]);
            scene.SetDirty(true);
        }

        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("Rendering & Wind");

    if (UI::BeginPropertyTable("TerrainRenderProps"))
    {
        UI::PropertyLabel("LOD Distance Scale");
        ImGui::SliderFloat("##LODDistScale", &comp.lodDistanceMultiplier, 0.25f, 4.0f, "%.2f");

        UI::PropertyLabel("Max CDLOD Levels");
        ImGui::SliderInt("##MaxLODLevels", &comp.maxLODLevels, 1, 8);

        if (TerrainBrushController::DrawLayerTextureFilterCombo(asset))
            scene.SetDirty(true);

        UI::PropertyLabel("Macro Anti-Tiling");
        ImGui::SliderFloat("##AntiTile", &comp.antiTilingStrength, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Triplanar Slope Start");
        ImGui::SliderFloat("##TriSlope", &comp.triplanarSlopeThreshold, 0.05f, 0.95f, "%.2f");

        UI::PropertyLabel("Cast Shadows");
        ImGui::Checkbox("##TerrainCastShad", &comp.castShadows);

        UI::PropertyLabel("Receive Shadows");
        ImGui::Checkbox("##TerrainRecvShad", &comp.receiveShadows);

        UI::PropertyLabel("Draw Grass");
        ImGui::Checkbox("##TerrainDrawGrass", &comp.drawGrass);

        UI::PropertyLabel("Draw Props");
        ImGui::Checkbox("##TerrainDrawTrees", &comp.drawTrees);

        const char* shadowCascadeOptions[] = { "Disabled", "Cascade 0", "Cascade 0 - 1", "Cascade 0 - 2", "Cascade 0 - 3" };
        if (comp.castShadows && comp.drawTrees)
        {
            UI::PropertyLabel("Prop Shadow Cascade");
            int propIdx = std::clamp(comp.propShadowMaxCascade + 1, 0, MaxShadowCascades);
            if (ImGui::Combo("##TerrainPropShadowCascade", &propIdx, shadowCascadeOptions, MaxShadowCascades + 1))
                comp.propShadowMaxCascade = propIdx - 1;
        }

        if (comp.castShadows && comp.drawGrass)
        {
            UI::PropertyLabel("Foliage Shadow Cascade");
            int foliageIdx = std::clamp(comp.foliageShadowMaxCascade + 1, 0, MaxShadowCascades);
            if (ImGui::Combo("##TerrainFoliageShadowCascade", &foliageIdx, shadowCascadeOptions, MaxShadowCascades + 1))
                comp.foliageShadowMaxCascade = foliageIdx - 1;
        }

        UI::PropertyLabel("Wind Direction");
        ImGui::SliderFloat("##WindDir", &comp.windDirectionDeg, 0.0f, 360.0f, "%.0f deg");

        UI::PropertyLabel("Wind Multiplier");
        ImGui::SliderFloat("##WindMult", &comp.globalWindMultiplier, 0.0f, 4.0f, "%.2f");

        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("Heightmap Import / Export");

    static bool s_FlipHeightmapY = false;
    ImGui::Checkbox("Flip Vertically on Import", &s_FlipHeightmapY);

    ImGui::Button("Drop Heightmap Texture", ImVec2(-FLT_MIN, 28.0f));
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr(static_cast<const char*>(payload->Data));
            std::filesystem::path droppedPath(pathStr);
            std::string ext = droppedPath.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".bmp" || ext == ".r16" || ext == ".raw")
            {
                const uint32_t res = asset.GetHeightResolution();
                TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
                auto beforeH = asset.GetHeights();
                if (TerrainSerializer::ImportHeightmap(assetPtr, droppedPath, s_FlipHeightmapY))
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainHeightStrokeCommand>(
                        asset.GetUUID(), fullRect, std::move(beforeH), asset.GetHeights(),
                        TerrainDirtyRect{}, std::vector<uint8_t>{}, std::vector<uint8_t>{},
                        "Import Heightmap"));
                    scene.SetDirty(true);
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    std::filesystem::path startDir = ProjectManager::IsProjectLoaded()
        ? ProjectManager::GetAssetDirectory()
        : std::filesystem::current_path();

    if (ImGui::Button("Import Heightmap...", ImVec2(-FLT_MIN, 24.0f)))
    {
        AssetUUID uuid = asset.GetUUID();
        bool flipY = s_FlipHeightmapY;
        EditorFileDialog::Open(
            "Import Heightmap",
            FileDialogMode::OpenFile,
            { ".png", ".r16", ".raw", ".jpg", ".tga" },
            startDir,
            [uuid, flipY](const std::filesystem::path& chosen) {
                auto targetAsset = AssetManager::Get().GetAsset<TerrainAsset>(uuid);
                if (!targetAsset)
                    return;

                const uint32_t res = targetAsset->GetHeightResolution();
                TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
                auto beforeH = targetAsset->GetHeights();
                if (TerrainSerializer::ImportHeightmap(targetAsset, chosen, flipY))
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainHeightStrokeCommand>(
                        uuid, fullRect, std::move(beforeH), targetAsset->GetHeights(),
                        TerrainDirtyRect{}, std::vector<uint8_t>{}, std::vector<uint8_t>{},
                        "Import Heightmap"));
                }
            }
        );
    }

    float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
    if (ImGui::Button("Export 16-bit PNG...", ImVec2(halfW, 24.0f)))
    {
        AssetUUID uuid = asset.GetUUID();
        EditorFileDialog::Open(
            "Export Heightmap (16-bit PNG)",
            FileDialogMode::SaveFile,
            { ".png" },
            startDir,
            [uuid](const std::filesystem::path& chosen) {
                auto targetAsset = AssetManager::Get().GetAsset<TerrainAsset>(uuid);
                if (targetAsset)
                    TerrainSerializer::ExportHeightmapPNG16(targetAsset, chosen);
            },
            "heightmap_16bit.png"
        );
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button("Export 16-bit RAW...", ImVec2(halfW, 24.0f)))
    {
        AssetUUID uuid = asset.GetUUID();
        EditorFileDialog::Open(
            "Export Heightmap (16-bit RAW)",
            FileDialogMode::SaveFile,
            { ".r16", ".raw" },
            startDir,
            [uuid](const std::filesystem::path& chosen) {
                auto targetAsset = AssetManager::Get().GetAsset<TerrainAsset>(uuid);
                if (targetAsset)
                    TerrainSerializer::ExportHeightmapRAW16(targetAsset, chosen);
            },
            "heightmap.r16"
        );
    }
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

TerrainEditorToolState& TerrainInspectors::GetToolState()
{
    return TerrainBrushController::GetToolState();
}

bool TerrainInspectors::IsBrushModeActive(Scene& scene, entt::entity selectedEntity)
{
    return TerrainBrushController::IsBrushModeActive(scene, selectedEntity);
}

void TerrainInspectors::HandleViewportBrush(Engine* engine,
                                            const ImVec2& displayPos,
                                            const ImVec2& displaySize,
                                            bool isBlockedByUI)
{
    TerrainBrushController::HandleViewportBrush(engine, displayPos, displaySize, isBlockedByUI);
}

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

void TerrainInspectors::Draw(Scene& scene, entt::entity selectedEntity)
{
    entt::registry& registry = scene.GetRegistry();

    UI::DrawComponent<TerrainComponent>("Terrain", registry, selectedEntity, [&](TerrainComponent& comp)
    {
        std::string currentTerrainLabel = TerrainBrushController::FormatAssetSlotName(comp.terrainAssetUUID, "");
        UI::DrawFullWidthAssetDropSlot("Drop Terrain Asset (.rterrain)", currentTerrainLabel, [&](const std::string& pathStr) {
            std::string lower = pathStr;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.ends_with(".rterrain"))
            {
                AssetUUID uuid = TerrainBrushController::ResolveAssetUUIDFromPath(pathStr);
                if (uuid.IsValid())
                    comp.SetTerrainAsset(uuid);
            }
        });

        Ref<TerrainAsset> asset = comp.GetTerrainAsset();

        float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
        if (ImGui::Button("New Terrain Asset", ImVec2(asset ? halfW : -FLT_MIN, 24.0f)))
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
                asset = comp.GetTerrainAsset();
                scene.SetDirty(true);
            }
        }

        if (asset)
        {
            ImGui::SameLine(0.0f, 4.0f);
            bool dirty = asset->IsAssetDirty();
            if (dirty)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.55f, 0.30f, 0.90f));

            const char* saveLabel = dirty ? "Save Terrain *" : "Save Terrain";
            if (ImGui::Button(saveLabel, ImVec2(halfW, 24.0f)))
                TerrainBrushController::SaveSingleTerrainAsset(asset);

            if (dirty)
                ImGui::PopStyleColor();
        }

        if (!asset || !asset->IsValid())
        {
            ImGui::Spacing();
            ImGui::TextDisabled("Assign or create a .rterrain asset to start sculpting.");
            return;
        }

        ImGui::Spacing();

        struct ModeBtnDef { const char* label; TerrainToolTab tab; };
        const ModeBtnDef modes[] = {
            { "Transform", TerrainToolTab::None },
            { "Sculpt",    TerrainToolTab::Sculpt },
            { "Paint",     TerrainToolTab::Paint },
            { "Grass",     TerrainToolTab::Grass },
            { "Props",     TerrainToolTab::Trees },
            { "Settings",  TerrainToolTab::Settings }
        };

        float totalW = ImGui::GetContentRegionAvail().x;
        float modeBtnW = std::max(46.0f, (totalW - 15.0f) / 6.0f);
        for (int i = 0; i < 6; ++i)
        {
            bool active = (TerrainBrushController::GetToolState().activeTab == modes[i].tab);
            if (active)
            {
                ImVec4 acc = GetAccentColor();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(acc.x, acc.y, acc.z, 0.80f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(acc.x, acc.y, acc.z, 0.95f));
            }
            if (ImGui::Button(modes[i].label, ImVec2(modeBtnW, 26.0f)))
                TerrainBrushController::GetToolState().activeTab = modes[i].tab;
            if (active)
                ImGui::PopStyleColor(2);
            if (i < 5)
                ImGui::SameLine(0.0f, 3.0f);
        }

        ImGui::Separator();

        switch (TerrainBrushController::GetToolState().activeTab)
        {
        case TerrainToolTab::None:
            ImGui::Spacing();
            ImGui::TextDisabled("Select Sculpt, Paint, Grass, or Props above to brush in the Viewport.");
            break;
        case TerrainToolTab::Sculpt:
            TerrainSculptToolUI::DrawTab(*asset);
            break;
        case TerrainToolTab::Paint:
            TerrainPaintTool::DrawTab(scene, *asset);
            break;
        case TerrainToolTab::Grass:
            TerrainFoliageTool::DrawGrassTab(scene, *asset);
            break;
        case TerrainToolTab::Trees:
            TerrainFoliageTool::DrawTreesTab(scene, *asset);
            break;
        case TerrainToolTab::Settings:
            DrawSettingsTab(scene, comp, asset);
            break;
        }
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
            changed |= ImGui::Checkbox("##TCTrees", &col.includeTreeColliders);

            UI::EndPropertyTable();
        }

        if (ImGui::CollapsingHeader("Collision Filter"))
            DrawCollisionFilterUI(col.collisionFilter, changed);

        if (changed)
            col.SetDirty();
    });
}
} // namespace rv


