#include "editorpch.h"
#include "EditorToast.h"
#include "Style.h"
#include <imgui.h>
#include <vector>
#include <mutex>
#include <algorithm>

namespace rv {

namespace {

struct ToastEntry
{
    std::string message;
    ToastType type = ToastType::Info;
    float duration = 2.5f;
    float elapsed = 0.0f;
};

std::mutex s_ToastMutex;
std::vector<ToastEntry> s_Toasts;

}

void EditorToast::Show(const std::string& message, ToastType type, float durationSeconds)
{
    if (message.empty())
        return;

    std::lock_guard<std::mutex> lock(s_ToastMutex);
    if (s_Toasts.size() >= 5)
        s_Toasts.erase(s_Toasts.begin());

    s_Toasts.push_back({ message, type, std::max(durationSeconds, 0.5f), 0.0f });
}

void EditorToast::Info(const std::string& message, float durationSeconds)
{
    Show(message, ToastType::Info, durationSeconds);
}

void EditorToast::Success(const std::string& message, float durationSeconds)
{
    Show(message, ToastType::Success, durationSeconds);
}

void EditorToast::Warning(const std::string& message, float durationSeconds)
{
    Show(message, ToastType::Warning, durationSeconds);
}

void EditorToast::Error(const std::string& message, float durationSeconds)
{
    Show(message, ToastType::Error, durationSeconds);
}

void EditorToast::Clear()
{
    std::lock_guard<std::mutex> lock(s_ToastMutex);
    s_Toasts.clear();
}

void EditorToast::Draw()
{
    std::vector<ToastEntry> snapshot;
    const float dt = ImGui::GetIO().DeltaTime;

    {
        std::lock_guard<std::mutex> lock(s_ToastMutex);
        if (s_Toasts.empty())
            return;

        for (auto& t : s_Toasts)
            t.elapsed += dt;

        s_Toasts.erase(
            std::remove_if(s_Toasts.begin(), s_Toasts.end(),
                [](const ToastEntry& t) { return t.elapsed >= t.duration; }),
            s_Toasts.end());

        snapshot = s_Toasts;
    }

    if (snapshot.empty())
        return;

    const ThemeTokens& tokens = GetThemeTokens();
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImDrawList* drawList = ImGui::GetForegroundDrawList(viewport);

    const float paddingX = 14.0f;
    const float paddingY = 10.0f;
    const float margin = 16.0f;
    const float spacing = 8.0f;
    const float minWidth = 220.0f;
    const float maxWidth = 420.0f;
    const float stripeWidth = 4.0f;

    float cursorY = viewport->Pos.y + viewport->Size.y - margin;

    for (int i = static_cast<int>(snapshot.size()) - 1; i >= 0; --i)
    {
        const ToastEntry& toast = snapshot[i];

        float alpha = 1.0f;
        const float fadeOutTime = 0.35f;
        const float fadeInTime = 0.12f;
        if (toast.elapsed < fadeInTime)
            alpha = toast.elapsed / fadeInTime;
        else if (toast.duration - toast.elapsed < fadeOutTime)
            alpha = std::max(0.0f, (toast.duration - toast.elapsed) / fadeOutTime);

        ImVec4 accentCol = tokens.Info;
        const char* tag = "INFO";
        switch (toast.type)
        {
        case ToastType::Success: accentCol = tokens.Success; tag = "OK"; break;
        case ToastType::Warning: accentCol = tokens.Warning; tag = "WARN"; break;
        case ToastType::Error:   accentCol = tokens.Error;   tag = "ERR"; break;
        case ToastType::Info:
        default:                 accentCol = tokens.Info;    tag = "INFO"; break;
        }

        ImFont* font = GetFont(EditorFont::Normal);
        float fontSize = font ? font->FontSize : ImGui::GetFontSize();
        ImVec2 textSize = font
            ? font->CalcTextSizeA(fontSize, maxWidth - paddingX * 2.0f - stripeWidth - 10.0f, maxWidth - paddingX * 2.0f - stripeWidth - 10.0f, toast.message.c_str())
            : ImGui::CalcTextSize(toast.message.c_str(), nullptr, false, maxWidth - paddingX * 2.0f);

        float boxW = std::clamp(textSize.x + paddingX * 2.0f + stripeWidth + 10.0f, minWidth, maxWidth);
        float boxH = textSize.y + paddingY * 2.0f;

        ImVec2 boxMax(viewport->Pos.x + viewport->Size.x - margin, cursorY);
        ImVec2 boxMin(boxMax.x - boxW, boxMax.y - boxH);

        ImVec4 bgCol = tokens.Mantle;
        bgCol.w *= 0.96f * alpha;
        ImVec4 borderCol = tokens.Border;
        borderCol.w *= alpha;
        ImVec4 textCol = tokens.Text;
        textCol.w *= alpha;
        accentCol.w *= alpha;

        drawList->AddRectFilled(boxMin, boxMax, ImGui::ColorConvertFloat4ToU32(bgCol), 6.0f);
        drawList->AddRect(boxMin, boxMax, ImGui::ColorConvertFloat4ToU32(borderCol), 6.0f, 0, 1.0f);

        ImVec2 stripeMin(boxMin.x + 1.0f, boxMin.y + 4.0f);
        ImVec2 stripeMax(boxMin.x + 1.0f + stripeWidth, boxMax.y - 4.0f);
        drawList->AddRectFilled(stripeMin, stripeMax, ImGui::ColorConvertFloat4ToU32(accentCol), 2.0f);

        ImVec2 textPos(boxMin.x + stripeWidth + paddingX, boxMin.y + paddingY);
        if (font)
        {
            drawList->AddText(font, fontSize, textPos, ImGui::ColorConvertFloat4ToU32(textCol),
                toast.message.c_str(), nullptr, maxWidth - paddingX * 2.0f - stripeWidth - 10.0f);
        }
        else
        {
            drawList->AddText(textPos, ImGui::ColorConvertFloat4ToU32(textCol), toast.message.c_str());
        }

        cursorY = boxMin.y - spacing;
    }
}

}
