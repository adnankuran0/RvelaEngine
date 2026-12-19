#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include "Renderer/Camera.h"
#include "Render/EditorCamera.h"
#include "GUI/Viewport.h"

namespace rv {

struct EditorCameraSettings
{
    float FOV = 90.0f;
    float OrthoSize = 10.0f;
    float NearClip = 0.1f;
    float FarClip = 1000.0f;
    int ProjectionType = 0; // 0 Perspective, 1 Orthographic
    float MovementSpeed = 3.0f;
    float SprintSpeed = 5.0f;
    float MouseSensitivity = 0.075f;
    float PositionSmoothness = 25.0f;

    glm::vec3 Position{ 0.0f, 2.0f, 5.0f };
    glm::vec3 TargetPosition{ 0.0f, 2.0f, 5.0f };
    glm::vec3 OrbitTarget{ 0.0f, 0.0f, 0.0f };
    float OrbitDistance = 5.0f;
    float Yaw = -90.0f;
    float Pitch = 0.0f;
};

struct ViewportGizmoSettings
{
    int GizmoMode = 0; // 0 World, 1 Local
    bool EnableSnap = false;
    float SnapTranslate = 1.0f;
    float SnapTranslateUI = 10.0f;
    float SnapRotate = 15.0f;
    float SnapScale = 0.5f;
    bool DrawColliders = false;
    bool DrawBoundingBoxes = false;
    bool DrawInfiniteGrid = true;
    bool DrawLODLevels = false;
    bool DrawSkeleton = true;
    bool DrawNavMesh = false;
    bool SelectRootEntity = true;
    bool DrawTransformGizmo = true;
    bool DrawSceneGizmos = true;
    bool ShowStatistics = true;
};

class EditorSettings
{
public:
    static EditorSettings& Get();

    void Load();
    void Save();

    void ApplyToCamera(EditorCamera& camera) const;
    void UpdateFromCamera(const EditorCamera& camera);

    void SaveCameraForScene(const std::string& scenePath, const EditorCamera& camera);
    bool LoadCameraForScene(const std::string& scenePath, EditorCamera& camera);

    void ApplyToViewport(Viewport& viewport) const;
    void UpdateFromViewport(const Viewport& viewport);

    EditorCameraSettings Camera;
    std::unordered_map<std::string, EditorCameraSettings> SceneCameraSettings;
    ViewportGizmoSettings ViewportSettings;
    int Theme = 0;
    std::unordered_map<std::string, bool> Panels;

private:
    EditorSettings() = default;
    static std::filesystem::path GetSettingsFilePath();
};

}
