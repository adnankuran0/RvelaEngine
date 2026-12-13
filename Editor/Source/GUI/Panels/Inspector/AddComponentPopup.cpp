#include "editorpch.h"
#include "AddComponentPopup.h"
#include "ComponentRegistry.h"
#include "InspectorContext.h"
#include "GUI/EditorUI.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include <algorithm>
#include <cctype>
#include <string>

namespace rv {

namespace {

std::string ToLowerCopy(const std::string& str)
{
    std::string out = str;
    std::transform(out.begin(), out.end(), out.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool DrawRegistryItem(const ComponentEntry& entry, bool showCategory, Scene& scene, entt::registry& registry, entt::entity entity)
{
    const bool alreadyHas = entry.has(registry, entity);
    const char* tag = alreadyHas ? "[Added]" : (showCategory ? entry.category.c_str() : nullptr);

    if (ImGui::MenuItem(entry.name.c_str(), tag, false, !alreadyHas))
    {
        entry.add(&scene, registry, entity);
        ImGui::CloseCurrentPopup();
    }

    if (alreadyHas && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("Already added to this entity");
    }

    return true;
}

} // namespace

void AddComponentPopup::Draw(Scene& scene, entt::entity selectedEntity)
{
    entt::registry& registry = scene.GetRegistry();

    float availWidth = ImGui::GetContentRegionAvail().x;
    float btnWidth = std::clamp(availWidth * 0.85f, 160.0f, 220.0f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availWidth - btnWidth) * 0.5f);

    const ThemeTokens& tokens = GetThemeTokens();

    ImGui::PushStyleColor(ImGuiCol_Button, tokens.AccentSubtle);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(tokens.AccentHover.x, tokens.AccentHover.y, tokens.AccentHover.z, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(tokens.AccentActive.x, tokens.AccentActive.y, tokens.AccentActive.z, 0.50f));
    ImGui::PushStyleColor(ImGuiCol_Text, tokens.Accent);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 6.0f));

    if (ImGui::Button("+ Add Component", ImVec2(btnWidth, 30.0f)))
        ImGui::OpenPopup("AddComponentPopup");

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);

    if (ImGui::BeginPopup("AddComponentPopup"))
    {
        static char filterBuf[128] = "";
        if (ImGui::IsWindowAppearing())
        {
            filterBuf[0] = '\0';
            ImGui::SetKeyboardFocusHere();
        }
        UI::DrawSearchInput("##AddCompFilter", filterBuf, sizeof(filterBuf), "Search Components...", 220.0f);
        ImGui::Separator();

        const auto& entries = ComponentRegistry::GetEntries();
        if (filterBuf[0] == '\0')
        {
            const auto categories = ComponentRegistry::GetCategories();
            for (const auto& cat : categories)
            {
                if (ImGui::BeginMenu(cat.c_str()))
                {
                    for (const auto& entry : entries)
                    {
                        if (entry.category == cat)
                            DrawRegistryItem(entry, false, scene, registry, selectedEntity);
                    }
                    ImGui::EndMenu();
                }
            }
        }
        else
        {
            std::string filterLower = ToLowerCopy(filterBuf);
            int matchCount = 0;
            for (const auto& entry : entries)
            {
                std::string nameLower = ToLowerCopy(entry.name);
                std::string catLower = ToLowerCopy(entry.category);
                if (nameLower.find(filterLower) != std::string::npos || catLower.find(filterLower) != std::string::npos)
                {
                    DrawRegistryItem(entry, true, scene, registry, selectedEntity);
                    ++matchCount;
                }
            }

            if (matchCount == 0)
                ImGui::TextDisabled("No matching components found");
        }

        if (!ImGui::IsPopupOpen("AddComponentPopup"))
            filterBuf[0] = '\0';

        ImGui::EndPopup();
    }
}

} // namespace rv
