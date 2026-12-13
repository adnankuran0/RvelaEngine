#include "editorpch.h"
#include "ConsolePanel.h"
#include "GUI/EditorConsoleSink.h"
#include "GUI/EditorToast.h"
#include "GUI/EditorUI.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

using namespace rv;

namespace {

std::string ToLowerCopy(const std::string& str)
{
    std::string out = str;
    std::transform(out.begin(), out.end(), out.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

void ConsolePanel::Draw()
{
    if (!m_IsOpen)
        return;

    const ThemeTokens& tokens = GetThemeTokens();
    ImGui::Begin("Console", nullptr);

    auto& sink = EditorConsoleSink::Get();

    if (ImGui::Button("Clear"))
        sink.Clear();

    ImGui::SameLine();
    ImGui::Checkbox("AutoScroll", &m_AutoScroll);

    ImGui::SameLine();
    UI::DrawSearchInput("##ConsoleFilter", m_FilterBuffer, sizeof(m_FilterBuffer), "Filter logs...", 180.0f);

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    char buf[48];
    snprintf(buf, sizeof(buf), "Info (%u)", sink.GetInfoCount());
    if (UI::DrawPillToggle(buf, m_ShowInfo))
        m_ShowInfo = !m_ShowInfo;
    ImGui::SameLine();

    snprintf(buf, sizeof(buf), "Warn (%u)", sink.GetWarnCount());
    if (UI::DrawPillToggle(buf, m_ShowWarn))
        m_ShowWarn = !m_ShowWarn;
    ImGui::SameLine();

    snprintf(buf, sizeof(buf), "Error (%u)", sink.GetErrorCount());
    if (UI::DrawPillToggle(buf, m_ShowError))
        m_ShowError = !m_ShowError;
    ImGui::SameLine();

    snprintf(buf, sizeof(buf), "Lua (%u)", sink.GetLuaCount());
    if (UI::DrawPillToggle(buf, m_ShowLua))
        m_ShowLua = !m_ShowLua;

    ImGui::Separator();

    ImGui::BeginChild("LogScrollRegion", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

    const std::string filterLower = ToLowerCopy(m_FilterBuffer);

    sink.ForEachMessage([&](const std::deque<LogMessage>& messages)
    {
        std::vector<size_t> visibleIndices;
        visibleIndices.reserve(messages.size());

        for (size_t i = 0; i < messages.size(); ++i)
        {
            const auto& msg = messages[i];
            if (!m_ShowTrace && (msg.level == LogLevel::Trace || msg.level == LogLevel::Debug)) continue;
            if (!m_ShowInfo && msg.level == LogLevel::Info) continue;
            if (!m_ShowWarn && msg.level == LogLevel::Warn) continue;
            if (!m_ShowError && (msg.level == LogLevel::Error || msg.level == LogLevel::Critical)) continue;
            if (!m_ShowLua && msg.level == LogLevel::Lua) continue;

            if (!filterLower.empty() && ToLowerCopy(msg.text).find(filterLower) == std::string::npos)
                continue;

            visibleIndices.push_back(i);
        }

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visibleIndices.size()));
        while (clipper.Step())
        {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            {
                const size_t msgIdx = visibleIndices[static_cast<size_t>(row)];
                const auto& msg = messages[msgIdx];

                ImVec4 color = tokens.Text;
                switch (msg.level)
                {
                case LogLevel::Trace:
                case LogLevel::Debug:    color = tokens.TextMuted; break;
                case LogLevel::Info:     color = tokens.Text; break;
                case LogLevel::Warn:     color = tokens.Warning; break;
                case LogLevel::Error:
                case LogLevel::Critical: color = tokens.Error; break;
                case LogLevel::Lua:      color = tokens.Info; break;
                }

                ImGui::PushID(static_cast<int>(msgIdx));

                std::string lineLabel;
                if (msg.count > 1)
                    lineLabel += "[" + std::to_string(msg.count) + "] ";
                if (msg.level == LogLevel::Lua)
                    lineLabel += "[LUA] ";
                lineLabel += msg.text;

                ImGui::PushStyleColor(ImGuiCol_Text, color);
                ImGui::Selectable(lineLabel.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick);
                ImGui::PopStyleColor();

                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    ImGui::SetClipboardText(msg.text.c_str());
                    EditorToast::Info("Log entry copied");
                }

                if (ImGui::BeginPopupContextItem("##LogEntryMenu"))
                {
                    if (ImGui::MenuItem("Copy Log Entry"))
                    {
                        ImGui::SetClipboardText(msg.text.c_str());
                        EditorToast::Info("Log entry copied");
                    }
                    if (ImGui::MenuItem("Copy All Visible Logs"))
                    {
                        std::string allText;
                        for (size_t idx : visibleIndices)
                        {
                            allText += messages[idx].text;
                            allText += '\n';
                        }
                        ImGui::SetClipboardText(allText.c_str());
                        EditorToast::Info("Copied all visible logs");
                    }
                    ImGui::EndPopup();
                }

                ImGui::PopID();
            }
        }
    });

    if (m_AutoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
        ImGui::SetScrollHereY(1.0f);

    ImGui::EndChild();
    ImGui::End();
}
