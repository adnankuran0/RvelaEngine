#include "editorpch.h"
#include "TerrainPanel.h"
#include "Inspector/InspectorUIUtils.h"
#include "GUI/Panels/Terrain/TerrainBrushController.h"
#include "GUI/Panels/Terrain/TerrainFoliageUI.h"
#include "GUI/Panels/Terrain/TerrainPaintUI.h"
#include "GUI/Panels/Terrain/TerrainSculptUI.h"
#include "AssetImporters/TerrainSerializer.h"
#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "GUI/EditorFileDialog.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <vector>

namespace rv {

namespace {

void DrawTerrainDimensions(Scene& scene, TerrainAsset& asset)
{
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
        int curFolliageIdx = 3;
        for (int i = 0; i < 6; ++i)
        {
            if (asset.GetSplatResolution() == mapChoices[i])
                curSplatIdx = i;
            if (asset.GetGrassResolution() == mapChoices[i])
                curFolliageIdx = i;
        }

        UI::PropertyLabel("Splatmap Resolution");
        if (ImGui::Combo("##SplatResCombo", &curSplatIdx, mapLabels, 6))
        {
            asset.ResizeSplatmaps(mapChoices[curSplatIdx]);
            scene.SetDirty(true);
        }

        UI::PropertyLabel("Folliage Map Resolution");
        if (ImGui::Combo("##FolliageResCombo", &curFolliageIdx, mapLabels, 6))
        {
            asset.ResizeGrassMaps(mapChoices[curFolliageIdx]);
            scene.SetDirty(true);
        }

        UI::EndPropertyTable();
    }
}

void DrawHeightmapIO(Scene& scene, const Ref<TerrainAsset>& assetPtr)
{
    TerrainAsset& asset = *assetPtr;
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

    if (ImGui::Button("Export 16-bit PNG...", ImVec2(-FLT_MIN, 24.0f)))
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
    if (ImGui::Button("Export 16-bit RAW...", ImVec2(-FLT_MIN, 24.0f)))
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

}

TerrainPanel::TerrainPanel()
    : EditorPanel("Terrain", false), m_SelectedTool(TerrainToolTab::Sculpt)
{
}

void TerrainPanel::OpenForTerrain(EntityUUID terrain)
{
    m_Target = terrain;
    m_FocusRequested = true;
    Open();
}

entt::entity TerrainPanel::Draw(Engine* engine)
{
    TerrainFoliageUI::FlushPropPhysics();
    if (!m_IsOpen)
    {
        TerrainBrush::GetToolState().activeTab = TerrainToolTab::None;
        return entt::null;
    }

    ImGui::SetNextWindowSize(ImVec2(840.0f, 430.0f), ImGuiCond_FirstUseEver);
    if (m_FocusRequested)
    {
        ImGui::SetNextWindowFocus();
        m_FocusRequested = false;
    }

    entt::entity brushTarget = entt::null;
    if (ImGui::Begin(GetName(), &m_IsOpen, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) && m_IsOpen)
        brushTarget = DrawContents(engine->GetActiveScene());
    ImGui::End();
    return brushTarget;
}

entt::entity TerrainPanel::DrawContents(Scene& scene)
{
    auto& tools = TerrainBrush::GetToolState();
    if (scene.GetState() != SceneState::EDIT)
    {
        tools.activeTab = TerrainToolTab::None;
        tools.rampHasStart = false;
        ImGui::TextDisabled("Terrain tools are available in Edit mode.");
        return entt::null;
    }

    auto& registry = scene.GetRegistry();
    const auto view = registry.view<TerrainComponent, TransformComponent, TagComponent, UUIDComponent>();
    std::vector<entt::entity> terrains;
    for (auto entity : view)
    {
        if (scene.IsEntityActive(entity))
            terrains.push_back(entity);
    }

    if (terrains.empty())
    {
        tools.activeTab = TerrainToolTab::None;
        m_Target = 0;
        m_LastBrushTarget = 0;
        ImGui::TextDisabled("No active terrain in this scene.");
        return entt::null;
    }

    auto entityUUID = [&](entt::entity entity) { return view.get<UUIDComponent>(entity).uuid; };
    const auto selected = std::find_if(terrains.begin(), terrains.end(), [&](entt::entity entity) {
        return entityUUID(entity) == m_Target;
    });

    entt::entity target;
    if (selected != terrains.end())
    {
        target = *selected;
    }
    else
    {
        target = *std::min_element(terrains.begin(), terrains.end(), [&](entt::entity a, entt::entity b) {
            const bool aAssigned = view.get<TerrainComponent>(a).terrainAssetUUID.IsValid();
            const bool bAssigned = view.get<TerrainComponent>(b).terrainAssetUUID.IsValid();
            if (aAssigned != bAssigned)
                return aAssigned;
            return entityUUID(a) < entityUUID(b);
        });
    }

    const auto& currentTerrain = view.get<TerrainComponent>(target);
    const Ref<TerrainAsset> currentAsset = currentTerrain.GetTerrainAsset();
    const bool canBrush = currentAsset && currentAsset->IsValid() && m_SelectedTool != TerrainToolTab::None;
    bool brushEnabled = tools.activeTab != TerrainToolTab::None;
    ImGui::BeginDisabled(!canBrush);
    ImGui::Checkbox("Brush", &brushEnabled);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Edit in the viewport.\n[ / ] adjusts radius. Shift reverses or erases.\nQ, W, E or R exits brush mode.");

    ImGui::SameLine();
    ImGui::BeginDisabled(!currentAsset || !currentAsset->IsValid());
    if (ImGui::Button(currentAsset && currentAsset->IsAssetDirty() ? "Save *###TerrainSave" : "Save###TerrainSave"))
        TerrainBrushController::SaveSingleTerrainAsset(currentAsset);
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (terrains.size() > 1)
    {
        ImGui::SetNextItemWidth(std::min(260.0f, ImGui::GetContentRegionAvail().x));
        if (ImGui::BeginCombo("##TerrainTarget", view.get<TagComponent>(target).tag.c_str()))
        {
            for (auto entity : terrains)
            {
                ImGui::PushID(static_cast<int>(entt::to_integral(entity)));
                if (ImGui::Selectable(view.get<TagComponent>(entity).tag.c_str(), entity == target))
                    target = entity;
                if (entity == target)
                    ImGui::SetItemDefaultFocus();
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
    }
    else
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(view.get<TagComponent>(target).tag.c_str());
    }

    m_Target = entityUUID(target);
    const auto& terrain = view.get<TerrainComponent>(target);
    if (m_LastBrushTarget != m_Target || m_LastBrushAsset != terrain.terrainAssetUUID)
    {
        TerrainBrush::CommitBrushStroke(scene);
        tools.rampHasStart = false;
        m_LastBrushTarget = m_Target;
        m_LastBrushAsset = terrain.terrainAssetUUID;
    }
    else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        TerrainBrush::CommitBrushStroke(scene);
    }

    const Ref<TerrainAsset> asset = terrain.GetTerrainAsset();
    if (asset && asset->IsValid() && ImGui::IsItemHovered())
    {
        const std::string assetName = TerrainBrushController::FormatAssetSlotName(asset->GetUUID(), "Terrain Asset");
        ImGui::SetTooltip("%s", assetName.c_str());
    }

    ImGui::Separator();
    const float navWidth = std::clamp(ImGui::GetContentRegionAvail().x * 0.23f, 72.0f, 104.0f);
    if (ImGui::BeginChild("TerrainNavigation", ImVec2(navWidth, 0.0f), ImGuiChildFlags_Borders))
    {
        struct ToolEntry
        {
            const char* label;
            TerrainToolTab tool;
        };
        constexpr ToolEntry entries[] = {
            { "Sculpt", TerrainToolTab::Sculpt },
            { "Paint", TerrainToolTab::Paint },
            { "Folliage", TerrainToolTab::Folliage },
            { "Props", TerrainToolTab::Props },
            { "Asset", TerrainToolTab::None }
        };
        for (const auto& entry : entries)
        {
            if (ImGui::Selectable(entry.label, m_SelectedTool == entry.tool, 0, ImVec2(0.0f, ImGui::GetFrameHeight())))
                m_SelectedTool = entry.tool;
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();

    const bool validAsset = asset && asset->IsValid();
    tools.activeTab = validAsset && brushEnabled ? m_SelectedTool : TerrainToolTab::None;
    if (ImGui::BeginChild("TerrainWorkspace", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
    {
        if (validAsset)
            DrawWorkspace(scene, asset);
        else
            ImGui::TextWrapped("Assign or create a terrain asset in the component Settings.");
    }
    ImGui::EndChild();

    return tools.activeTab != TerrainToolTab::None ? target : entt::null;
}

void TerrainPanel::DrawWorkspace(Scene& scene, const Ref<TerrainAsset>& asset)
{
    ImGui::PushID(static_cast<int>(m_SelectedTool));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7.0f, 4.0f));

    const auto drawBrush = [&]() {
        switch (m_SelectedTool)
        {
        case TerrainToolTab::Paint: TerrainPaintUI::DrawBrush(); break;
        case TerrainToolTab::Folliage: TerrainFoliageUI::DrawFolliageBrush(); break;
        case TerrainToolTab::Props: TerrainFoliageUI::DrawPropBrush(); break;
        default: break;
        }
    };
    const auto drawDetails = [&]() {
        switch (m_SelectedTool)
        {
        case TerrainToolTab::Paint: TerrainPaintUI::DrawLayers(scene, *asset); break;
        case TerrainToolTab::Folliage: TerrainFoliageUI::DrawFolliagePrototypes(scene, *asset); break;
        case TerrainToolTab::Props: TerrainFoliageUI::DrawPropPrototypes(scene, *asset); break;
        default: break;
        }
    };

    const float available = ImGui::GetContentRegionAvail().x;
    if (m_SelectedTool == TerrainToolTab::Sculpt || m_SelectedTool == TerrainToolTab::None)
    {
        const float maxWidth = m_SelectedTool == TerrainToolTab::Sculpt ? 350.0f : 440.0f;
        if (ImGui::BeginChild("ToolSettings", ImVec2(std::min(available, maxWidth), 0.0f), ImGuiChildFlags_Borders))
        {
            if (m_SelectedTool == TerrainToolTab::Sculpt)
            {
                TerrainSculptUI::DrawTab(*asset);
            }
            else
            {
                if (ImGui::CollapsingHeader("Dimensions & Resolution", ImGuiTreeNodeFlags_DefaultOpen))
                    DrawTerrainDimensions(scene, *asset);
                if (ImGui::CollapsingHeader("Heightmap Import / Export", ImGuiTreeNodeFlags_DefaultOpen))
                    DrawHeightmapIO(scene, asset);
            }
        }
        ImGui::EndChild();
    }
    else if (available >= 600.0f)
    {
        constexpr float brushWidth = 260.0f;
        const char* detailsTitle = m_SelectedTool == TerrainToolTab::Paint ? "Layers" : "Prototypes";
        if (ImGui::BeginChild("BrushSettings", ImVec2(brushWidth, 0.0f), ImGuiChildFlags_Borders))
        {
            ImGui::SeparatorText("Brush");
            drawBrush();
        }
        ImGui::EndChild();
        ImGui::SameLine();

        const float detailsWidth = std::min(460.0f, ImGui::GetContentRegionAvail().x);
        if (ImGui::BeginChild("ToolDetails", ImVec2(detailsWidth, 0.0f), ImGuiChildFlags_Borders))
        {
            ImGui::SeparatorText(detailsTitle);
            drawDetails();
        }
        ImGui::EndChild();
    }
    else if (ImGui::BeginTabBar("TerrainCompactWorkspace", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        if (ImGui::BeginTabItem("Brush"))
        {
            if (ImGui::BeginChild("CompactBrush", ImVec2(std::min(available, 310.0f), 0.0f), ImGuiChildFlags_Borders))
                drawBrush();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(m_SelectedTool == TerrainToolTab::Paint ? "Layers" : "Prototypes"))
        {
            if (ImGui::BeginChild("CompactDetails", ImVec2(std::min(available, 460.0f), 0.0f), ImGuiChildFlags_Borders))
                drawDetails();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopID();
}

}
