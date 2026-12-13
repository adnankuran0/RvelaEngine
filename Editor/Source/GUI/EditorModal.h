#pragma once

#include <functional>
#include <string>

namespace rv {

class Engine;

class EditorModal
{
public:
    static void Confirm(
        const std::string& title,
        const std::string& message,
        std::function<void()> onConfirm,
        const std::string& confirmLabel = "Confirm",
        bool destructive = false);

    static void ConfirmSaveDiscardCancel(
        const std::string& title,
        const std::string& message,
        std::function<bool()> onSave,
        std::function<void()> onProceed);

    static void ConfirmUnsavedScene(
        Engine& engine,
        std::function<void()> onProceed,
        const std::string& actionDescription = "continuing");

    static void Draw();
    static bool IsOpen();
};

}
