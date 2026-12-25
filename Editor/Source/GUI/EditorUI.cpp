#include "editorpch.h"
#include "Asset/AssetRegistry.h"
#include "Core/Path.h"
#include "EditorUI.h"
#include "Asset/AssetManager.h"
#include "Core/ProjectManager.h"
#include "GUI/Panels/ThumbnailCache.h"
#include "Scene/Scene.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "EditorUtils.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cctype>
#include <cstring>

namespace rv::UI {

namespace {

std::function<void(const std::filesystem::path&)> s_AssetFocusCallback;

std::string ToLowerCopy(const std::string& str)
{
    std::string out = str;
    std::transform(out.begin(), out.end(), out.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool MatchesExtensionList(const std::filesystem::path& path, const std::vector<std::string>& allowedExtensions)
{
    if (allowedExtensions.empty())
        return true;

    std::string ext = ToLowerCopy(path.extension().string());
    for (const auto& allowed : allowedExtensions)
    {
        if (ext == ToLowerCopy(allowed))
            return true;
    }
    return false;
}

void DrawResetButtonAndLabel(const char* label, const std::function<void()>& onReset)
{
    const ThemeTokens& tokens = GetThemeTokens();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.AccentSubtle);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.AccentActive);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    float btnH = ImGui::GetFrameHeight();
    if (ImGui::Button("R", ImVec2(btnH, btnH)))
    {
        onReset();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine(0.0f, 4.0f);
    ImGui::TextUnformatted(label);
}

} // namespace

void SetAssetFocusCallback(std::function<void(const std::filesystem::path&)> callback)
{
    s_AssetFocusCallback = std::move(callback);
}

void FocusAssetInBrowser(const std::filesystem::path& path)
{
    if (s_AssetFocusCallback && !path.empty())
        s_AssetFocusCallback(path);
}

AssetUUID ResolveAssetUUIDFromPath(const std::string& pathStr)
{
    if (pathStr.empty())
        return AssetUUID::Invalid();

    auto& assetReg = AssetManager::Get().GetRegistry();
    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
    if (!uuid.IsValid())
        uuid = assetReg.GetUUID(pathStr);
    if (!uuid.IsValid())
    {
        std::filesystem::path p(pathStr);
        if (std::filesystem::exists(p))
            uuid = assetReg.GetOrCreateMeta(p).uuid;
    }
    return uuid;
}

bool DrawTextureSlot(
    const char* id,
    const char* hintText,
    AssetUUID& uuid,
    const std::function<void(const AssetUUID&)>& onChanged)
{
    static const std::vector<std::string> k_TextureExts = {
        ".png", ".jpg", ".jpeg", ".tga", ".hdr", ".bmp", ".rtex", ".texture"
    };

    const ThemeTokens& tokens = GetThemeTokens();
    bool changed = false;
    ImGui::PushID(id);

    std::string displayText = hintText ? hintText : "None (Texture)";
    std::filesystem::path assetPath;
    ImTextureID thumb = 0;

    if (uuid.IsValid())
    {
        assetPath = EditorUtils::GetAssetSourcePath(uuid);
        std::string fn = EditorUtils::GetAssetFileName(uuid);
        if (!fn.empty())
            displayText = fn;
        else if (!assetPath.empty())
            displayText = assetPath.filename().string();
        else
            displayText = "Texture Asset";

        if (!assetPath.empty())
            thumb = ThumbnailCache::Get().GetThumbnail(assetPath);
    }

    const float slotH = ImGui::GetFrameHeight();
    const float previewSize = slotH;
    const bool hasValue = uuid.IsValid();
    const float actionButtonsW = hasValue ? (slotH * 2.0f + 6.0f) : 0.0f;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float nameBtnW = std::max(avail - previewSize - 4.0f - actionButtonsW, 40.0f);

    // Left square thumbnail preview
    ImVec2 thumbPos = ImGui::GetCursorScreenPos();
    ImVec2 thumbMax(thumbPos.x + previewSize, thumbPos.y + previewSize);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(thumbPos, thumbMax, ImGui::ColorConvertFloat4ToU32(tokens.Crust), 4.0f);

    if (thumb != 0)
    {
        dl->AddImage(thumb, ImVec2(thumbPos.x + 1.0f, thumbPos.y + 1.0f), ImVec2(thumbMax.x - 1.0f, thumbMax.y - 1.0f));
    }
    else
    {
        ImTextureID fallbackIcon = (ImTextureID)(intptr_t)IconLibrary::Get().GetIcon(EditorIcon::Texture).GetID();
        if (fallbackIcon)
        {
            float pad = 4.0f;
            ImVec4 tint = hasValue ? tokens.Text : tokens.TextMuted;
            dl->AddImage(fallbackIcon,
                ImVec2(thumbPos.x + pad, thumbPos.y + pad),
                ImVec2(thumbMax.x - pad, thumbMax.y - pad),
                ImVec2(0, 0), ImVec2(1, 1),
                ImGui::ColorConvertFloat4ToU32(tint));
        }
    }
    dl->AddRect(thumbPos, thumbMax, ImGui::ColorConvertFloat4ToU32(tokens.Border), 4.0f);

    if (ImGui::InvisibleButton("##TexPreviewBtn", ImVec2(previewSize, previewSize)))
        ImGui::OpenPopup("TexturePickerPopup");

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr(static_cast<const char*>(payload->Data));
            if (MatchesExtensionList(std::filesystem::path(pathStr), k_TextureExts))
            {
                AssetUUID droppedUuid = ResolveAssetUUIDFromPath(pathStr);
                if (droppedUuid.IsValid())
                {
                    uuid = droppedUuid;
                    if (onChanged) onChanged(uuid);
                    changed = true;
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    // Right name button
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.Surface1);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.Surface2);
    ImGui::PushStyleColor(ImGuiCol_Text, hasValue ? tokens.Text : tokens.TextMuted);
    if (ImGui::Button(displayText.c_str(), ImVec2(nameBtnW, slotH)))
        ImGui::OpenPopup("TexturePickerPopup");
    ImGui::PopStyleColor(4);

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr(static_cast<const char*>(payload->Data));
            if (MatchesExtensionList(std::filesystem::path(pathStr), k_TextureExts))
            {
                AssetUUID droppedUuid = ResolveAssetUUIDFromPath(pathStr);
                if (droppedUuid.IsValid())
                {
                    uuid = droppedUuid;
                    if (onChanged) onChanged(uuid);
                    changed = true;
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (hasValue)
    {
        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("O##LocateTex", ImVec2(slotH, slotH)))
        {
            if (!assetPath.empty())
                FocusAssetInBrowser(assetPath);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Locate in Asset Browser");

        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("X##ClearTex", ImVec2(slotH, slotH)))
        {
            uuid = AssetUUID::Invalid();
            if (onChanged) onChanged(uuid);
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Clear");
    }

    if (ImGui::BeginPopup("TexturePickerPopup"))
    {
        static char s_TexPickerSearch[128] = "";
        if (ImGui::IsWindowAppearing())
            s_TexPickerSearch[0] = '\0';

        DrawSearchInput("##TexPickerSearch", s_TexPickerSearch, sizeof(s_TexPickerSearch), "Search textures...", 240.0f);
        ImGui::Separator();

        ImGui::BeginChild("##TexPickerList", ImVec2(260.0f, 220.0f), false);
        if (ImGui::Selectable("None", !uuid.IsValid()))
        {
            uuid = AssetUUID::Invalid();
            if (onChanged) onChanged(uuid);
            changed = true;
            ImGui::CloseCurrentPopup();
        }

        if (ProjectManager::IsProjectLoaded())
        {
            const auto& assetDir = ProjectManager::GetAssetDirectory();
            std::string searchLower = ToLowerCopy(s_TexPickerSearch);
            std::error_code ec;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(assetDir, ec))
            {
                if (!entry.is_regular_file())
                    continue;
                const auto& p = entry.path();
                if (!MatchesExtensionList(p, k_TextureExts))
                    continue;

                std::string name = p.filename().string();
                if (!searchLower.empty() && ToLowerCopy(name).find(searchLower) == std::string::npos)
                    continue;

                AssetUUID entryUuid = AssetManager::Get().GetRegistry().GetUUID(p);
                if (!entryUuid.IsValid())
                    continue;

                bool selected = (entryUuid == uuid);
                if (ImGui::Selectable(name.c_str(), selected))
                {
                    uuid = entryUuid;
                    if (onChanged) onChanged(uuid);
                    changed = true;
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    ImGui::PopID();
    return changed;
}

bool DrawSearchInput(const char* id, char* buf, size_t bufSize, const char* hint, float width)
{
    if (!buf || bufSize == 0)
        return false;

    const ThemeTokens& tokens = GetThemeTokens();
    ImGui::PushID(id);

    float availWidth = (width > 0.0f) ? width : ImGui::GetContentRegionAvail().x;
    bool hasText = (buf[0] != '\0');
    float clearBtnSize = ImGui::GetFrameHeight();
    float inputWidth = hasText ? std::max(availWidth - clearBtnSize - 4.0f, 40.0f) : availWidth;

    ImGui::PushStyleColor(ImGuiCol_FrameBg, tokens.Crust);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, tokens.Surface1);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);

    ImGui::SetNextItemWidth(inputWidth);
    bool changed = ImGui::InputTextWithHint("##Search", hint ? hint : "Search...", buf, bufSize);

    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    if (hasText)
    {
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.Surface1);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.Surface2);
        if (ImGui::Button("X##ClearSearch", ImVec2(clearBtnSize, clearBtnSize)))
        {
            buf[0] = '\0';
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Clear search");
        ImGui::PopStyleColor(3);
    }

    ImGui::PopID();
    return changed;
}

bool DrawSearchInput(const char* id, std::string& text, const char* hint, float width)
{
    char buf[512];
    std::strncpy(buf, text.c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    if (DrawSearchInput(id, buf, sizeof(buf), hint, width))
    {
        text = buf;
        return true;
    }
    return false;
}

bool DrawSectionHeader(const char* label, EditorIcon icon, bool defaultOpen)
{
    const ThemeTokens& tokens = GetThemeTokens();
    ImGui::PushID(label);

    ImGui::PushStyleColor(ImGuiCol_Header, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, tokens.Surface1);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, tokens.Surface2);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
    if (defaultOpen)
        flags |= ImGuiTreeNodeFlags_DefaultOpen;

    PushFont(EditorFont::Heading);
    bool open = ImGui::TreeNodeEx("##SectionNode", flags, "      %s", label);
    PopFont();

    ImVec2 rectMin = ImGui::GetItemRectMin();
    ImVec2 rectMax = ImGui::GetItemRectMax();
    float iconSize = 15.0f;
    float iconY = rectMin.y + ((rectMax.y - rectMin.y) - iconSize) * 0.5f;
    float iconX = rectMin.x + 26.0f;
    ImTextureID tex = (ImTextureID)(intptr_t)IconLibrary::Get().GetIcon(icon).GetID();
    if (tex)
    {
        ImGui::GetWindowDrawList()->AddImage(tex, ImVec2(iconX, iconY), ImVec2(iconX + iconSize, iconY + iconSize));
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    ImGui::PopID();
    return open;
}

bool DrawSectionHeader(const char* label, bool defaultOpen)
{
    const ThemeTokens& tokens = GetThemeTokens();
    ImGui::PushStyleColor(ImGuiCol_Header, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, tokens.Surface1);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, tokens.Surface2);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
    if (defaultOpen)
        flags |= ImGuiTreeNodeFlags_DefaultOpen;

    PushFont(EditorFont::Heading);
    bool open = ImGui::TreeNodeEx(label, flags);
    PopFont();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    return open;
}

bool DrawPillToggle(const char* label, bool active, const ImVec2& size)
{
    const ThemeTokens& tokens = GetThemeTokens();

    if (active)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, tokens.Accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.AccentHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.AccentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, GetSelectionTextColor());
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Button, tokens.Surface0);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.Surface1);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.Surface2);
        ImGui::PushStyleColor(ImGuiCol_Text, tokens.TextMuted);
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 4.0f));
    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);

    return clicked;
}

void DrawBadge(const char* text, const ImVec4& color)
{
    if (!text || text[0] == '\0')
        return;

    PushFont(EditorFont::Small);
    ImVec2 textSize = ImGui::CalcTextSize(text);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 pad(6.0f, 2.0f);
    ImVec2 boxMax(pos.x + textSize.x + pad.x * 2.0f, pos.y + textSize.y + pad.y * 2.0f);

    ImVec4 bgCol(color.x, color.y, color.z, 0.20f);
    ImVec4 borderCol(color.x, color.y, color.z, 0.55f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, boxMax, ImGui::ColorConvertFloat4ToU32(bgCol), 4.0f);
    dl->AddRect(pos, boxMax, ImGui::ColorConvertFloat4ToU32(borderCol), 4.0f, 0, 1.0f);
    dl->AddText(ImVec2(pos.x + pad.x, pos.y + pad.y), ImGui::ColorConvertFloat4ToU32(color), text);

    ImGui::Dummy(ImVec2(boxMax.x - pos.x, boxMax.y - pos.y));
    PopFont();
}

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
    const ImVec4& colActive)
{
    bool changed = false;

    ImGui::PushStyleColor(ImGuiCol_Button, colNormal);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, colActive);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    if (ImGui::Button(axisLabel, ImVec2(buttonWidth, buttonWidth)))
    {
        value = resetValue;
        changed = true;
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine(0.0f, 2.0f);
    ImGui::SetNextItemWidth(inputWidth);
    std::string dragLabel = std::string("##") + axisLabel;
    if (ImGui::DragFloat(dragLabel.c_str(), &value, speed, min, max, "%.2f"))
    {
        changed = true;
    }

    return changed;
}

bool DrawVec3Row(
    const char* label,
    glm::vec3& values,
    float resetValue,
    float speed,
    float min,
    float max,
    bool isScale,
    bool* lockRatio,
    bool* outChangedX,
    bool* outChangedY,
    bool* outChangedZ)
{
    const ThemeTokens& tokens = GetThemeTokens();
    ImGui::TableNextRow(ImGuiTableRowFlags_None, 24.0f);
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();

    ImGui::PushID(label);
    bool changed = false;
    DrawResetButtonAndLabel(label, [&]() {
        values = glm::vec3(resetValue);
        changed = true;
    });

    ImGui::TableSetColumnIndex(1);

    ImGuiStyle& style = ImGui::GetStyle();
    float buttonWidth = ImGui::GetFrameHeight();
    float totalWidth = ImGui::GetContentRegionAvail().x;
    float itemSpacing = style.ItemSpacing.x;
    float inputWidth = std::max((totalWidth - (buttonWidth * 3.0f) - (itemSpacing * 5.0f)) / 3.0f, 1.0f);

    bool chX = DrawAxisControl("X", values.x, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisX, tokens.AxisXHover, tokens.AxisXActive);
    ImGui::SameLine(0.0f, itemSpacing);
    bool chY = DrawAxisControl("Y", values.y, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisY, tokens.AxisYHover, tokens.AxisYActive);
    ImGui::SameLine(0.0f, itemSpacing);
    bool chZ = DrawAxisControl("Z", values.z, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisZ, tokens.AxisZHover, tokens.AxisZActive);

    if (outChangedX) *outChangedX = chX;
    if (outChangedY) *outChangedY = chY;
    if (outChangedZ) *outChangedZ = chZ;

    ImGui::PopID();
    return changed || chX || chY || chZ;
}

bool DrawVec2Row(
    const char* label,
    glm::vec2& values,
    float resetValue,
    float speed,
    float min,
    float max)
{
    const ThemeTokens& tokens = GetThemeTokens();
    ImGui::TableNextRow(ImGuiTableRowFlags_None, 24.0f);
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();

    ImGui::PushID(label);
    bool changed = false;
    DrawResetButtonAndLabel(label, [&]() {
        values = glm::vec2(resetValue);
        changed = true;
    });

    ImGui::TableSetColumnIndex(1);

    ImGuiStyle& style = ImGui::GetStyle();
    float buttonWidth = ImGui::GetFrameHeight();
    float totalWidth = ImGui::GetContentRegionAvail().x;
    float itemSpacing = style.ItemSpacing.x;
    float inputWidth = std::max((totalWidth - (buttonWidth * 2.0f) - (itemSpacing * 3.0f)) / 2.0f, 1.0f);

    bool chX = DrawAxisControl("X", values.x, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisX, tokens.AxisXHover, tokens.AxisXActive);
    ImGui::SameLine(0.0f, itemSpacing);
    bool chY = DrawAxisControl("Y", values.y, resetValue, speed, min, max, buttonWidth, inputWidth, tokens.AxisY, tokens.AxisYHover, tokens.AxisYActive);

    ImGui::PopID();
    return changed || chX || chY;
}

bool DrawAssetSlot(
    const char* id,
    const char* hintText,
    AssetUUID& uuid,
    const std::vector<std::string>& allowedExtensions,
    const std::function<void(const AssetUUID&)>& onChanged,
    const std::function<void(const std::string&)>& onDropPath)
{
    const ThemeTokens& tokens = GetThemeTokens();
    bool changed = false;
    ImGui::PushID(id);

    std::string displayText = hintText ? hintText : "None";
    std::filesystem::path assetPath;
    if (uuid.IsValid())
    {
        assetPath = EditorUtils::GetAssetSourcePath(uuid);
        std::string fn = EditorUtils::GetAssetFileName(uuid);
        if (!fn.empty())
            displayText = fn;
        else if (!assetPath.empty())
            displayText = assetPath.filename().string();
    }

    float avail = ImGui::GetContentRegionAvail().x;
    float btnH = ImGui::GetFrameHeight();
    bool hasValue = uuid.IsValid();
    float actionButtonsW = hasValue ? (btnH * 2.0f + 6.0f) : 0.0f;
    float mainBtnW = std::max(avail - actionButtonsW, 40.0f);

    ImGui::PushStyleColor(ImGuiCol_Button, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.Surface1);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.Surface2);
    ImGui::PushStyleColor(ImGuiCol_Text, hasValue ? tokens.Text : tokens.TextMuted);
    if (ImGui::Button(displayText.c_str(), ImVec2(mainBtnW, btnH)))
    {
        ImGui::OpenPopup("AssetPickerPopup");
    }
    ImGui::PopStyleColor(4);

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr(static_cast<const char*>(payload->Data));
            std::filesystem::path p(pathStr);
            if (MatchesExtensionList(p, allowedExtensions))
            {
                if (onDropPath)
                {
                    onDropPath(pathStr);
                    changed = true;
                }
                else
                {
                    AssetUUID droppedUuid = ResolveAssetUUIDFromPath(pathStr);
                    if (droppedUuid.IsValid())
                    {
                        uuid = droppedUuid;
                        if (onChanged) onChanged(uuid);
                        changed = true;
                    }
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (hasValue)
    {
        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("O##LocateAsset", ImVec2(btnH, btnH)))
        {
            if (!assetPath.empty())
                FocusAssetInBrowser(assetPath);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Locate in Asset Browser");

        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("X##ClearAsset", ImVec2(btnH, btnH)))
        {
            uuid = AssetUUID{};
            if (onChanged) onChanged(uuid);
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Clear");
    }

    if (ImGui::BeginPopup("AssetPickerPopup"))
    {
        static char s_PickerSearch[128] = "";
        if (ImGui::IsWindowAppearing())
            s_PickerSearch[0] = '\0';

        DrawSearchInput("##AssetPickerSearch", s_PickerSearch, sizeof(s_PickerSearch), "Search assets...", 240.0f);
        ImGui::Separator();

        ImGui::BeginChild("##AssetPickerList", ImVec2(260.0f, 220.0f), false);
        if (ImGui::Selectable("None", !uuid.IsValid()))
        {
            uuid = AssetUUID{};
            if (onChanged) onChanged(uuid);
            changed = true;
            ImGui::CloseCurrentPopup();
        }

        if (ProjectManager::IsProjectLoaded())
        {
            const auto& assetDir = ProjectManager::GetAssetDirectory();
            std::string searchLower = ToLowerCopy(s_PickerSearch);
            std::error_code ec;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(assetDir, ec))
            {
                if (!entry.is_regular_file())
                    continue;
                const auto& p = entry.path();
                if (!MatchesExtensionList(p, allowedExtensions))
                    continue;

                std::string name = p.filename().string();
                if (!searchLower.empty() && ToLowerCopy(name).find(searchLower) == std::string::npos)
                    continue;

                AssetUUID entryUuid = AssetManager::Get().GetRegistry().GetUUID(p);
                if (!entryUuid.IsValid())
                    continue;

                bool selected = (entryUuid == uuid);
                if (ImGui::Selectable(name.c_str(), selected))
                {
                    uuid = entryUuid;
                    if (onChanged) onChanged(uuid);
                    changed = true;
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    ImGui::PopID();
    return changed;
}

bool DrawAssetPathSlot(
    const char* id,
    const char* hintText,
    std::string& currentPath,
    const std::vector<std::string>& allowedExtensions,
    const std::function<void(const std::string&)>& onChanged)
{
    const ThemeTokens& tokens = GetThemeTokens();
    bool changed = false;
    ImGui::PushID(id);

    bool hasValue = !currentPath.empty();
    std::string displayText = hasValue ? std::filesystem::path(currentPath).filename().string() : (hintText ? hintText : "None");

    float avail = ImGui::GetContentRegionAvail().x;
    float btnH = ImGui::GetFrameHeight();
    float actionButtonsW = hasValue ? (btnH * 2.0f + 6.0f) : 0.0f;
    float mainBtnW = std::max(avail - actionButtonsW, 40.0f);

    ImGui::PushStyleColor(ImGuiCol_Button, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.Surface1);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.Surface2);
    ImGui::PushStyleColor(ImGuiCol_Text, hasValue ? tokens.Text : tokens.TextMuted);
    if (ImGui::Button(displayText.c_str(), ImVec2(mainBtnW, btnH)))
    {
        ImGui::OpenPopup("AssetPathPickerPopup");
    }
    ImGui::PopStyleColor(4);

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr(static_cast<const char*>(payload->Data));
            if (MatchesExtensionList(std::filesystem::path(pathStr), allowedExtensions))
            {
                currentPath = pathStr;
                if (onChanged) onChanged(currentPath);
                changed = true;
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (hasValue)
    {
        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("O##LocateAssetPath", ImVec2(btnH, btnH)))
        {
            FocusAssetInBrowser(currentPath);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Locate in Asset Browser");

        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("X##ClearAssetPath", ImVec2(btnH, btnH)))
        {
            currentPath.clear();
            if (onChanged) onChanged(currentPath);
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Clear");
    }

    if (ImGui::BeginPopup("AssetPathPickerPopup"))
    {
        static char s_PathPickerSearch[128] = "";
        if (ImGui::IsWindowAppearing())
            s_PathPickerSearch[0] = '\0';

        DrawSearchInput("##AssetPathPickerSearch", s_PathPickerSearch, sizeof(s_PathPickerSearch), "Search assets...", 240.0f);
        ImGui::Separator();

        ImGui::BeginChild("##AssetPathPickerList", ImVec2(260.0f, 220.0f), false);
        if (ImGui::Selectable("None", currentPath.empty()))
        {
            currentPath.clear();
            if (onChanged) onChanged(currentPath);
            changed = true;
            ImGui::CloseCurrentPopup();
        }

        if (ProjectManager::IsProjectLoaded())
        {
            const auto& assetDir = ProjectManager::GetAssetDirectory();
            std::string searchLower = ToLowerCopy(s_PathPickerSearch);
            std::error_code ec;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(assetDir, ec))
            {
                if (!entry.is_regular_file())
                    continue;
                const auto& p = entry.path();
                if (!MatchesExtensionList(p, allowedExtensions))
                    continue;

                std::string name = p.filename().string();
                if (!searchLower.empty() && ToLowerCopy(name).find(searchLower) == std::string::npos)
                    continue;

                std::string fullStr = p.string();
                bool selected = (fullStr == currentPath);
                if (ImGui::Selectable(name.c_str(), selected))
                {
                    currentPath = fullStr;
                    if (onChanged) onChanged(currentPath);
                    changed = true;
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    ImGui::PopID();
    return changed;
}

bool DrawEntitySlot(
    const char* id,
    const char* hintText,
    Scene* scene,
    entt::entity& currentEntity,
    const std::function<void(entt::entity)>& onChanged)
{
    const ThemeTokens& tokens = GetThemeTokens();
    bool changed = false;
    ImGui::PushID(id);

    bool hasEntity = (scene != nullptr && currentEntity != entt::null && scene->GetRegistry().valid(currentEntity));
    std::string displayText = hintText ? hintText : "None (Entity)";
    if (hasEntity)
    {
        if (scene->GetRegistry().any_of<TagComponent>(currentEntity))
            displayText = scene->GetRegistry().get<TagComponent>(currentEntity).tag;
        else
            displayText = "Entity";
    }

    float avail = ImGui::GetContentRegionAvail().x;
    float btnH = ImGui::GetFrameHeight();
    float clearW = hasEntity ? (btnH + 3.0f) : 0.0f;
    float mainBtnW = std::max(avail - clearW, 40.0f);

    ImGui::PushStyleColor(ImGuiCol_Button, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.Surface1);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.Surface2);
    ImGui::PushStyleColor(ImGuiCol_Text, hasEntity ? tokens.Text : tokens.TextMuted);
    if (ImGui::Button(displayText.c_str(), ImVec2(mainBtnW, btnH)))
    {
        if (scene)
            ImGui::OpenPopup("EntityPickerPopup");
    }
    ImGui::PopStyleColor(4);

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
        {
            if (payload->DataSize == sizeof(entt::entity))
            {
                entt::entity dropped = *static_cast<const entt::entity*>(payload->Data);
                if (scene && dropped != entt::null && scene->GetRegistry().valid(dropped))
                {
                    currentEntity = dropped;
                    if (onChanged) onChanged(currentEntity);
                    changed = true;
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (hasEntity)
    {
        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("X##ClearEntity", ImVec2(btnH, btnH)))
        {
            currentEntity = entt::null;
            if (onChanged) onChanged(currentEntity);
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Clear");
    }

    if (scene && ImGui::BeginPopup("EntityPickerPopup"))
    {
        static char s_EntitySearch[128] = "";
        if (ImGui::IsWindowAppearing())
            s_EntitySearch[0] = '\0';

        DrawSearchInput("##EntityPickerSearch", s_EntitySearch, sizeof(s_EntitySearch), "Search entities...", 220.0f);
        ImGui::Separator();

        ImGui::BeginChild("##EntityPickerList", ImVec2(240.0f, 220.0f), false);
        if (ImGui::Selectable("None", currentEntity == entt::null))
        {
            currentEntity = entt::null;
            if (onChanged) onChanged(currentEntity);
            changed = true;
            ImGui::CloseCurrentPopup();
        }

        std::string searchLower = ToLowerCopy(s_EntitySearch);
        auto& reg = scene->GetRegistry();
        entt::entity root = scene->GetRootEntity();
        auto view = reg.view<TagComponent>();
        for (auto e : view)
        {
            if (e == root)
                continue;
            const std::string& tag = view.get<TagComponent>(e).tag;
            if (!searchLower.empty() && ToLowerCopy(tag).find(searchLower) == std::string::npos)
                continue;

            bool selected = (e == currentEntity);
            ImGui::PushID(static_cast<int>(e));
            if (ImGui::Selectable(tag.c_str(), selected))
            {
                currentEntity = e;
                if (onChanged) onChanged(currentEntity);
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    ImGui::PopID();
    return changed;
}

bool DrawEntityUUIDSlot(
    const char* id,
    const char* hintText,
    Scene* scene,
    EntityUUID& currentEntityUUID,
    entt::entity excludeEntity,
    const std::function<void(EntityUUID)>& onChanged)
{
    const ThemeTokens& tokens = GetThemeTokens();
    bool changed = false;
    ImGui::PushID(id);

    std::string displayText = hintText ? hintText : "None (Entity)";
    bool hasValue = (currentEntityUUID != 0);

    if (hasValue && scene)
    {
        auto& reg = scene->GetRegistry();
        const auto& uuidMap = scene->GetUUIDEntityMap();
        auto it = uuidMap.find(currentEntityUUID);
        if (it != uuidMap.end() && reg.valid(it->second) && reg.any_of<TagComponent>(it->second))
            displayText = reg.get<TagComponent>(it->second).tag;
        else
            displayText = "<Missing Entity>";
    }

    float avail = ImGui::GetContentRegionAvail().x;
    float btnH = ImGui::GetFrameHeight();
    float clearW = hasValue ? (btnH + 3.0f) : 0.0f;
    float mainBtnW = std::max(avail - clearW, 40.0f);

    ImGui::PushStyleColor(ImGuiCol_Button, tokens.Surface0);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.Surface1);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens.Surface2);
    ImGui::PushStyleColor(ImGuiCol_Text, hasValue ? tokens.Text : tokens.TextMuted);
    if (ImGui::Button(displayText.c_str(), ImVec2(mainBtnW, btnH)))
    {
        if (scene)
            ImGui::OpenPopup("EntityUUIDPickerPopup");
    }
    ImGui::PopStyleColor(4);

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
        {
            if (payload->DataSize == sizeof(entt::entity) && scene)
            {
                entt::entity dropped = *static_cast<const entt::entity*>(payload->Data);
                auto& reg = scene->GetRegistry();
                if (dropped != entt::null && dropped != excludeEntity && reg.valid(dropped) && reg.any_of<UUIDComponent>(dropped))
                {
                    currentEntityUUID = reg.get<UUIDComponent>(dropped).uuid;
                    if (onChanged) onChanged(currentEntityUUID);
                    changed = true;
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (hasValue)
    {
        ImGui::SameLine(0.0f, 3.0f);
        if (ImGui::Button("X##ClearEntityUUID", ImVec2(btnH, btnH)))
        {
            currentEntityUUID = EntityUUID{};
            if (onChanged) onChanged(currentEntityUUID);
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Clear");
    }

    if (scene && ImGui::BeginPopup("EntityUUIDPickerPopup"))
    {
        static char s_EntityUUIDSearch[128] = "";
        if (ImGui::IsWindowAppearing())
            s_EntityUUIDSearch[0] = '\0';

        DrawSearchInput("##EntityUUIDPickerSearch", s_EntityUUIDSearch, sizeof(s_EntityUUIDSearch), "Search entities...", 220.0f);
        ImGui::Separator();

        ImGui::BeginChild("##EntityUUIDPickerList", ImVec2(240.0f, 220.0f), false);
        if (ImGui::Selectable("None", currentEntityUUID == 0))
        {
            currentEntityUUID = EntityUUID{};
            if (onChanged) onChanged(currentEntityUUID);
            changed = true;
            ImGui::CloseCurrentPopup();
        }

        std::string searchLower = ToLowerCopy(s_EntityUUIDSearch);
        auto& reg = scene->GetRegistry();
        entt::entity root = scene->GetRootEntity();
        auto view = reg.view<TagComponent, UUIDComponent>();
        for (auto e : view)
        {
            if (e == root || e == excludeEntity)
                continue;
            const std::string& tag = view.get<TagComponent>(e).tag;
            if (!searchLower.empty() && ToLowerCopy(tag).find(searchLower) == std::string::npos)
                continue;

            EntityUUID euuid = view.get<UUIDComponent>(e).uuid;
            bool selected = (euuid == currentEntityUUID);
            ImGui::PushID(static_cast<int>(e));
            if (ImGui::Selectable(tag.c_str(), selected))
            {
                currentEntityUUID = euuid;
                if (onChanged) onChanged(currentEntityUUID);
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    ImGui::PopID();
    return changed;
}

} // namespace rv::UI
