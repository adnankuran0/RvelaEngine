#pragma once

#include <imgui.h>
#include <string>

namespace rv {

enum class EditorTheme
{
    DeepSlate = 0,
    TokyoNight,
    Catppuccin,
    ObsidianCarbon,
    WarmCharcoal
};

enum class EditorFont
{
    Small = 0,
    Normal,
    Heading
};

struct ThemeTokens
{
    // Surfaces
    ImVec4 Base;
    ImVec4 Mantle;
    ImVec4 Crust;
    ImVec4 Surface0;
    ImVec4 Surface1;
    ImVec4 Surface2;

    // Borders
    ImVec4 Border;
    ImVec4 BorderSubtle;

    // Accent
    ImVec4 Accent;
    ImVec4 AccentHover;
    ImVec4 AccentActive;
    ImVec4 AccentSubtle;

    // Text
    ImVec4 Text;
    ImVec4 TextDisabled;
    ImVec4 TextMuted;

    // Status
    ImVec4 Success;
    ImVec4 Warning;
    ImVec4 Error;
    ImVec4 Info;

    // Axis
    ImVec4 AxisX;
    ImVec4 AxisXHover;
    ImVec4 AxisXActive;
    ImVec4 AxisY;
    ImVec4 AxisYHover;
    ImVec4 AxisYActive;
    ImVec4 AxisZ;
    ImVec4 AxisZHover;
    ImVec4 AxisZActive;

    // Asset Types
    ImVec4 AssetPrefab;
    ImVec4 AssetScript;
    ImVec4 AssetMaterial;
    ImVec4 AssetMesh;
    ImVec4 AssetTexture;
    ImVec4 AssetScene;
    ImVec4 AssetAudio;
    ImVec4 AssetShader;
    ImVec4 AssetAnimation;
    ImVec4 AssetFolder;
    ImVec4 AssetDefault;
};

void SetStyle(EditorTheme theme = EditorTheme::DeepSlate);
void ApplyTheme(EditorTheme theme);
EditorTheme GetCurrentTheme();
const char* GetThemeName(EditorTheme theme);
int GetThemeCount();

const ThemeTokens& GetThemeTokens();
ImVec4 GetAssetExtensionColor(const std::string& ext);

ImFont* GetFont(EditorFont font);
void PushFont(EditorFont font);
void PopFont();

struct ScopedFont
{
    explicit ScopedFont(EditorFont font) { PushFont(font); }
    ~ScopedFont() { PopFont(); }
};

ImVec4 GetAccentColor();
ImVec4 GetAccentHoverColor();
ImVec4 GetAccentActiveColor();
ImVec4 GetMutedTextColor();
ImVec4 GetSuccessColor();
ImVec4 GetWarningColor();
ImVec4 GetErrorColor();
ImVec4 GetDarkTextColor();
bool IsAccentBright();
ImVec4 GetSelectionTextColor();

}
