#pragma once

#include "GUI/Style.h"
#include "Render/IconLibrary.h"
#include "Asset/AssetUUID.h"
#include "Scene/EntityUUID.h"
#include <imgui.h>
#include <glm/glm.hpp>
#include <entt/entt.h>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace rv {
class Scene;
}

namespace rv::UI {

bool DrawSearchInput(const char* id, char* buf, size_t bufSize, const char* hint = "Search...", float width = -1.0f);
bool DrawSearchInput(const char* id, std::string& text, const char* hint = "Search...", float width = -1.0f);

bool DrawSectionHeader(const char* label, EditorIcon icon, bool defaultOpen = true);
bool DrawSectionHeader(const char* label, bool defaultOpen = true);

bool DrawPillToggle(const char* label, bool active, const ImVec2& size = ImVec2(0.0f, 0.0f));
void DrawBadge(const char* text, const ImVec4& color);

bool DrawAxisControl(
    const char* axisLabel,
    float& value,
    float resetValue,
    float speed,
    float min,
    float max,
    float buttonWidth,
    float inputWidth,
    const ImVec4& colNormal,
    const ImVec4& colHover,
    const ImVec4& colActive);

bool DrawVec3Row(
    const char* label,
    glm::vec3& values,
    float resetValue = 0.0f,
    float speed = 0.1f,
    float min = 0.0f,
    float max = 0.0f,
    bool isScale = false,
    bool* lockRatio = nullptr,
    bool* outChangedX = nullptr,
    bool* outChangedY = nullptr,
    bool* outChangedZ = nullptr);

bool DrawVec2Row(
    const char* label,
    glm::vec2& values,
    float resetValue = 0.0f,
    float speed = 0.1f,
    float min = 0.0f,
    float max = 0.0f);

AssetUUID ResolveAssetUUIDFromPath(const std::string& pathStr);

bool DrawTextureSlot(
    const char* id,
    const char* hintText,
    AssetUUID& uuid,
    const std::function<void(const AssetUUID&)>& onChanged = nullptr);

bool DrawAssetSlot(
    const char* id,
    const char* hintText,
    AssetUUID& uuid,
    const std::vector<std::string>& allowedExtensions,
    const std::function<void(const AssetUUID&)>& onChanged = nullptr,
    const std::function<void(const std::string&)>& onDropPath = nullptr);

bool DrawAssetPathSlot(
    const char* id,
    const char* hintText,
    std::string& currentPath,
    const std::vector<std::string>& allowedExtensions,
    const std::function<void(const std::string&)>& onChanged = nullptr);

bool DrawEntitySlot(
    const char* id,
    const char* hintText,
    Scene* scene,
    entt::entity& currentEntity,
    const std::function<void(entt::entity)>& onChanged = nullptr);

bool DrawEntityUUIDSlot(
    const char* id,
    const char* hintText,
    Scene* scene,
    EntityUUID& currentEntityUUID,
    entt::entity excludeEntity = entt::null,
    const std::function<void(EntityUUID)>& onChanged = nullptr);

void SetAssetFocusCallback(std::function<void(const std::filesystem::path&)> callback);
void FocusAssetInBrowser(const std::filesystem::path& path);

}
