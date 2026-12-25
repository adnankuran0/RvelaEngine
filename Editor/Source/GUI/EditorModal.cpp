#include "editorpch.h"
#include "Scene/Scene.h"
#include "EditorModal.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "EditorActions.h"
#include "GUI/Style.h"
#include <imgui.h>

namespace rv {

namespace {

enum class ModalKind
{
    None = 0,
    Confirm,
    SaveDiscardCancel
};

struct ModalState
{
    ModalKind kind = ModalKind::None;
    bool shouldOpen = false;
    bool isOpen = false;
    std::string title;
    std::string message;
    std::string confirmLabel = "Confirm";
    bool destructive = false;

    std::function<void()> onConfirm;
    std::function<bool()> onSave;
    std::function<void()> onProceed;
};

ModalState s_Modal;

} // namespace

void EditorModal::Confirm(
    const std::string& title,
    const std::string& message,
    std::function<void()> onConfirm,
    const std::string& confirmLabel,
    bool destructive)
{
    s_Modal.kind = ModalKind::Confirm;
    s_Modal.title = title;
    s_Modal.message = message;
    s_Modal.confirmLabel = confirmLabel;
    s_Modal.destructive = destructive;
    s_Modal.onConfirm = std::move(onConfirm);
    s_Modal.onSave = nullptr;
    s_Modal.onProceed = nullptr;
    s_Modal.shouldOpen = true;
}

void EditorModal::ConfirmSaveDiscardCancel(
    const std::string& title,
    const std::string& message,
    std::function<bool()> onSave,
    std::function<void()> onProceed)
{
    s_Modal.kind = ModalKind::SaveDiscardCancel;
    s_Modal.title = title;
    s_Modal.message = message;
    s_Modal.destructive = false;
    s_Modal.onConfirm = nullptr;
    s_Modal.onSave = std::move(onSave);
    s_Modal.onProceed = std::move(onProceed);
    s_Modal.shouldOpen = true;
}

void EditorModal::ConfirmUnsavedScene(
    Engine& engine,
    std::function<void()> onProceed,
    const std::string& actionDescription)
{
    if (!ProjectManager::IsProjectLoaded() || !engine.GetActiveScene().IsDirty())
    {
        if (onProceed)
            onProceed();
        return;
    }

    std::string sceneName = engine.GetActiveScene().GetName();
    if (sceneName.empty())
        sceneName = "Untitled";

    std::string msg = "Scene '" + sceneName + "' has unsaved changes.\nDo you want to save before " + actionDescription + "?";
    ConfirmSaveDiscardCancel(
        "Unsaved Changes",
        msg,
        [&engine]() { return EditorActions::SaveScene(engine); },
        std::move(onProceed));
}

bool EditorModal::IsOpen()
{
    return s_Modal.isOpen || s_Modal.shouldOpen;
}

void EditorModal::Draw()
{
    if (s_Modal.kind == ModalKind::None)
        return;

    const char* popupId = "##EditorConfirmModal";
    if (s_Modal.shouldOpen)
    {
        ImGui::OpenPopup(popupId);
        s_Modal.shouldOpen = false;
        s_Modal.isOpen = true;
    }

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(420.0f, 0.0f), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar))
    {
        const ThemeTokens& tokens = GetThemeTokens();

        PushFont(EditorFont::Heading);
        ImGui::TextUnformatted(s_Modal.title.c_str());
        PopFont();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 390.0f);
        ImGui::TextUnformatted(s_Modal.message.c_str());
        ImGui::PopTextWrapPos();

        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (s_Modal.kind == ModalKind::Confirm)
        {
            const float btnW = 100.0f;
            const float totalW = btnW * 2.0f + 8.0f;
            float avail = ImGui::GetContentRegionAvail().x;
            if (avail > totalW)
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - totalW);

            if (s_Modal.destructive)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, tokens.Error);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(tokens.Error.x, tokens.Error.y, tokens.Error.z, 0.85f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
            else
            {
                ImGui::PushStyleColor(ImGuiCol_Button, tokens.Accent);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.AccentHover);
                ImGui::PushStyleColor(ImGuiCol_Text, GetSelectionTextColor());
            }

            if (ImGui::Button(s_Modal.confirmLabel.c_str(), ImVec2(btnW, 28.0f)))
            {
                auto cb = std::move(s_Modal.onConfirm);
                s_Modal.kind = ModalKind::None;
                s_Modal.isOpen = false;
                ImGui::CloseCurrentPopup();
                if (cb) cb();
            }
            ImGui::PopStyleColor(3);

            ImGui::SameLine(0.0f, 8.0f);
            if (ImGui::Button("Cancel", ImVec2(btnW, 28.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                s_Modal.kind = ModalKind::None;
                s_Modal.isOpen = false;
                s_Modal.onConfirm = nullptr;
                ImGui::CloseCurrentPopup();
            }
        }
        else if (s_Modal.kind == ModalKind::SaveDiscardCancel)
        {
            const float btnW = 105.0f;
            const float totalW = btnW * 3.0f + 16.0f;
            float avail = ImGui::GetContentRegionAvail().x;
            if (avail > totalW)
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - totalW);

            ImGui::PushStyleColor(ImGuiCol_Button, tokens.Accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens.AccentHover);
            ImGui::PushStyleColor(ImGuiCol_Text, GetSelectionTextColor());
            if (ImGui::Button("Save", ImVec2(btnW, 28.0f)))
            {
                auto saveCb = std::move(s_Modal.onSave);
                auto procCb = std::move(s_Modal.onProceed);
                s_Modal.kind = ModalKind::None;
                s_Modal.isOpen = false;
                ImGui::CloseCurrentPopup();
                if (!saveCb || saveCb())
                {
                    if (procCb) procCb();
                }
            }
            ImGui::PopStyleColor(3);

            ImGui::SameLine(0.0f, 8.0f);
            if (ImGui::Button("Don't Save", ImVec2(btnW, 28.0f)))
            {
                auto procCb = std::move(s_Modal.onProceed);
                s_Modal.kind = ModalKind::None;
                s_Modal.isOpen = false;
                s_Modal.onSave = nullptr;
                ImGui::CloseCurrentPopup();
                if (procCb) procCb();
            }

            ImGui::SameLine(0.0f, 8.0f);
            if (ImGui::Button("Cancel", ImVec2(btnW, 28.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                s_Modal.kind = ModalKind::None;
                s_Modal.isOpen = false;
                s_Modal.onSave = nullptr;
                s_Modal.onProceed = nullptr;
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::EndPopup();
    }
    else
    {
        s_Modal.isOpen = false;
    }
}

}
