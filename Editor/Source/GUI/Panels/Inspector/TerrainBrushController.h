#pragma once

#include "TerrainInspectors.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TerrainAsset.h"
#include "ImGui/imgui.h"
#include <glm/glm.hpp>
#include <random>
#include <string>
#include <vector>

namespace rv {

struct BrushAlphaMask
{
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<float> alpha;
    uint32_t previewTex = 0;
};

struct BrushDabSampler
{
    float radius = 1.0f;
    float invRadius = 1.0f;
    float falloff = 0.55f;
    float cosRot = 1.0f;
    float sinRot = 0.0f;
    bool hasRotation = false;
    const BrushAlphaMask* mask = nullptr;

    float Sample(float dx, float dz) const;
};

struct ActiveBrushStroke
{
    bool active = false;
    TerrainToolTab mode = TerrainToolTab::None;
    TerrainSculptTool sculptTool = TerrainSculptTool::RaiseLower;
    AssetUUID terrainUUID = AssetUUID::Invalid();
    entt::entity entity = entt::null;

    glm::vec3 lastHitLocal{ 0.0f };
    bool hasLastHit = false;

    std::vector<float> initialHeights;
    std::vector<uint8_t> initialHoles;
    TerrainDirtyRect heightRect;
    TerrainDirtyRect holeRect;

    std::vector<uint8_t> initialSplat0;
    std::vector<uint8_t> initialSplat1;
    TerrainDirtyRect splatRect;

    size_t grassProtoIndex = 0;
    std::vector<uint8_t> initialGrass;
    TerrainDirtyRect grassRect;

    std::vector<TerrainTreeInstance> initialTrees;
    bool treesModified = false;

    void Reset();
};

class TerrainBrushController
{
public:
    static TerrainEditorToolState& GetToolState();
    static ActiveBrushStroke& GetActiveStroke();
    static std::mt19937& GetRng();

    static bool IsBrushModeActive(Scene& scene, entt::entity selectedEntity);
    static void HandleViewportBrush(Engine* engine,
                                    const ImVec2& displayPos,
                                    const ImVec2& displaySize,
                                    bool isBlockedByUI);

    static void BeginBrushStroke(TerrainAsset& asset, entt::entity entity);
    static void CommitBrushStroke(Scene& scene);
    static void DrawCommonBrushSliders();
    static bool DrawLayerTextureFilterCombo(TerrainAsset& asset);

    static BrushDabSampler MakeBrushDabSampler(float localRadius);
    static float FBMNoise2D(float x, float y, int seed);
    static float ComputeFalloffWeight(float dist, float radius, float falloff);

    static AssetUUID ResolveAssetUUIDFromPath(const std::string& pathStr);
    static std::string FormatAssetSlotName(const AssetUUID& uuid, const char* emptyHint);
    static AssetUUID ResolvePrefabDropUUID(const std::string& pathStr);
    static bool IsTextureAssetPath(const std::string& p);
    static bool IsMeshAssetPath(const std::string& p);
    static bool IsMaterialAssetPath(const std::string& p);
    static std::filesystem::path MakeUniqueTerrainPath(const std::filesystem::path& dir, const std::string& baseName);
    static bool SaveSingleTerrainAsset(const Ref<TerrainAsset>& asset);

    template<typename ResolveFn>
    static bool DrawAssetDropFieldCustom(const char* id, AssetUUID& ioUUID, const char* emptyHint, ResolveFn&& resolvePath)
    {
        bool changed = false;
        ImGui::PushID(id);

        const float clearBtnW = ioUUID.IsValid() ? 22.0f : 0.0f;
        const float slotW = std::max(40.0f, ImGui::GetContentRegionAvail().x - (ioUUID.IsValid() ? (clearBtnW + 4.0f) : 0.0f));
        std::string label = FormatAssetSlotName(ioUUID, emptyHint);

        ImGui::Button(label.c_str(), ImVec2(slotW, 22.0f));
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
            {
                std::string pathStr(static_cast<const char*>(payload->Data));
                AssetUUID dropped = resolvePath(pathStr);
                if (dropped.IsValid() && dropped != ioUUID)
                {
                    ioUUID = dropped;
                    changed = true;
                }
            }
            ImGui::EndDragDropTarget();
        }

        if (ioUUID.IsValid())
        {
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::Button("X", ImVec2(clearBtnW, 22.0f)))
            {
                ioUUID = AssetUUID::Invalid();
                changed = true;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Clear Asset");
        }

        ImGui::PopID();
        return changed;
    }

    template<typename FilterFn>
    static bool DrawAssetDropField(const char* id, AssetUUID& ioUUID, const char* emptyHint, FilterFn&& acceptPath)
    {
        return DrawAssetDropFieldCustom(id, ioUUID, emptyHint, [&](const std::string& pathStr) -> AssetUUID {
            return acceptPath(pathStr) ? ResolveAssetUUIDFromPath(pathStr) : AssetUUID::Invalid();
        });
    }
};

}
