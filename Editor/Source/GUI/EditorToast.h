#pragma once

#include <string>

namespace rv {

enum class ToastType
{
    Info = 0,
    Success,
    Warning,
    Error
};

class EditorToast
{
public:
    static void Show(const std::string& message, ToastType type = ToastType::Info, float durationSeconds = 2.5f);
    static void Info(const std::string& message, float durationSeconds = 2.5f);
    static void Success(const std::string& message, float durationSeconds = 2.5f);
    static void Warning(const std::string& message, float durationSeconds = 3.0f);
    static void Error(const std::string& message, float durationSeconds = 3.5f);

    static void Draw();
    static void Clear();
};

}
