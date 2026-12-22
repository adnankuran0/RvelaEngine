#pragma once

#include "Asset/AssetManager.h"
#include "Asset/Types/TerrainAsset.h"
#include <entt/entt.h>
#include "ImGui/imgui.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace rv {

class Engine;
class Scene;

enum class TerrainToolTab : int
{
    None = 0,
    Sculpt,
    Paint,
    Folliage,
    Props
};

enum class TerrainSculptTool : int
{
    RaiseLower = 0,
    Smooth,
    Flatten,
    Ramp,
    Noise,
    Hole
};

struct TerrainEditorToolState
{
    TerrainToolTab activeTab = TerrainToolTab::None;
    TerrainSculptTool sculptTool = TerrainSculptTool::RaiseLower;

    float brushRadius = 10.0f;
    float brushFalloff = 0.55f;
    float brushStrength = 0.45f;
    float brushSpacing = 0.20f;
    float brushRotationDeg = 0.0f;
    bool brushRandomRotation = false;
    AssetUUID customBrushMaskUUID = AssetUUID::Invalid();

    float flattenTargetNormHeight = 0.15f;
    bool rampHasStart = false;
    glm::vec3 rampStartLocal{ 0.0f };
    float noiseFrequency = 0.06f;
    int noiseSeed = 1337;

    int selectedLayer = 0;
    float paintTargetWeight = 1.0f;

    int selectedFolliageProto = 0;
    float folliageTargetDensity = 1.0f;

    int selectedPropProto = 0;
    int propBrushDensity = 3;
    float propMinSpacing = 3.0f;

};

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
    const Scene* scene = nullptr;

    glm::vec3 lastHitLocal{ 0.0f };
    bool hasLastHit = false;

    std::vector<float> initialHeights;
    std::vector<uint8_t> initialHoles;
    TerrainDirtyRect heightRect;
    TerrainDirtyRect holeRect;

    std::vector<uint8_t> initialSplat0;
    std::vector<uint8_t> initialSplat1;
    TerrainDirtyRect splatRect;

    size_t folliageProtoIndex = 0;
    std::vector<uint8_t> initialFolliage;
    TerrainDirtyRect folliageRect;

    std::vector<TerrainTreeInstance> initialProps;
    bool propsModified = false;

    void Reset();
};

class TerrainBrushController
{
public:
    static TerrainEditorToolState& GetToolState();
    static ActiveBrushStroke& GetActiveStroke();
    static std::mt19937& GetRng();

    static bool IsBrushModeActive(const Scene& scene, entt::entity terrain);
    static void HandleViewportBrush(Engine* engine,
                                    entt::entity terrain,
                                    const ImVec2& displayPos,
                                    const ImVec2& displaySize,
                                    bool isBlockedByUI);

    static void CommitBrushStroke(Scene& scene);
    static void DrawCommonBrushSettings();
    static void DrawBrushMask();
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
        const float slotW = std::max(1.0f, ImGui::GetContentRegionAvail().x - (ioUUID.IsValid() ? (clearBtnW + 4.0f) : 0.0f));
        std::string label = FormatAssetSlotName(ioUUID, emptyHint);

        ImGui::Button(label.c_str(), ImVec2(slotW, ImGui::GetFrameHeight()));
        if (ImGui::IsItemHovered() && ImGui::CalcTextSize(label.c_str()).x + 2.0f * ImGui::GetStyle().FramePadding.x > slotW)
            ImGui::SetTooltip("%s", label.c_str());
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
            if (ImGui::Button("X", ImVec2(clearBtnW, ImGui::GetFrameHeight())))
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

private:
    static void BeginBrushStroke(Scene& scene, TerrainAsset& asset, entt::entity entity);
};

}
