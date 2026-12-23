#pragma once

#include "Asset/AssetManager.h"
#include "Tools/Terrain/TerrainBrush.h"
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

class TerrainBrushController
{
public:
    static bool IsBrushModeActive(const Scene& scene, entt::entity terrain);
    static void HandleViewportBrush(Engine* engine,
                                    entt::entity terrain,
                                    const ImVec2& displayPos,
                                    const ImVec2& displaySize,
                                    bool isBlockedByUI);

    static void DrawCommonBrushSettings();
    static void DrawBrushMask();
    static void DrawTexturePreview(const AssetUUID& uuid);
    static bool DrawLayerTextureFilterCombo(TerrainAsset& asset);

    static AssetUUID ResolveAssetUUIDFromPath(const std::string& pathStr);
    static std::string FormatAssetSlotName(const AssetUUID& uuid, const char* emptyHint);
    static AssetUUID ResolvePrefabDropUUID(const std::string& pathStr);
    static bool IsTextureAssetPath(const std::string& p);
    static bool IsMeshAssetPath(const std::string& p);
    static bool IsMaterialAssetPath(const std::string& p);
    static std::filesystem::path MakeUniqueTerrainPath(const std::filesystem::path& dir, const std::string& baseName);
    static bool SaveSingleTerrainAsset(const Ref<TerrainAsset>& asset);

    template<typename ResolveFn>
    static bool DrawAssetDropFieldCustom(const char* id, AssetUUID& ioUUID, const char* emptyHint, ResolveFn&& resolvePath, bool previewTexture = false)
    {
        bool changed = false;
        ImGui::PushID(id);

        const float clearBtnW = ioUUID.IsValid() ? 22.0f : 0.0f;
        const float slotW = std::max(1.0f, ImGui::GetContentRegionAvail().x - (ioUUID.IsValid() ? (clearBtnW + 4.0f) : 0.0f));
        std::string label = FormatAssetSlotName(ioUUID, emptyHint);

        ImGui::Button(label.c_str(), ImVec2(slotW, ImGui::GetFrameHeight()));
        if (previewTexture && ioUUID.IsValid() && ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(label.c_str());
            DrawTexturePreview(ioUUID);
            ImGui::EndTooltip();
        }
        else if (ImGui::IsItemHovered() && ImGui::CalcTextSize(label.c_str()).x + 2.0f * ImGui::GetStyle().FramePadding.x > slotW)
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
    static bool DrawAssetDropField(const char* id, AssetUUID& ioUUID, const char* emptyHint, FilterFn&& acceptPath, bool previewTexture = false)
    {
        return DrawAssetDropFieldCustom(id, ioUUID, emptyHint, [&](const std::string& pathStr) -> AssetUUID {
            return acceptPath(pathStr) ? ResolveAssetUUIDFromPath(pathStr) : AssetUUID::Invalid();
        }, previewTexture);
    }
};

}
