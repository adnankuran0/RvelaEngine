#pragma once
#include "Scene/Scene.h"
#include "Scene/Entity.h"
#include "ImGui/imgui.h"
#include <glm/glm.hpp>

namespace rv {

class Engine;

enum class TerrainToolTab : int
{
    None = 0,
    Sculpt,
    Paint,
    Grass,
    Trees,
    Settings
};

enum class TerrainSculptTool : int
{
    RaiseLower = 0,
    Smooth,
    Flatten,
    Ramp,
    Noise,
    Hole
};

struct TerrainEditorToolState
{
    TerrainToolTab activeTab = TerrainToolTab::None;
    TerrainSculptTool sculptTool = TerrainSculptTool::RaiseLower;

    float brushRadius = 10.0f;
    float brushFalloff = 0.55f;
    float brushStrength = 0.45f;
    float brushSpacing = 0.20f;

    float flattenTargetNormHeight = 0.15f;
    bool rampHasStart = false;
    glm::vec3 rampStartLocal{ 0.0f };
    float noiseFrequency = 0.06f;
    int noiseSeed = 1337;

    int selectedLayer = 0;
    float paintTargetWeight = 1.0f;

    int selectedGrassProto = 0;
    float grassTargetDensity = 1.0f;

    float autoGrassMinHeight = 0.0f;
    float autoGrassMaxHeight = 200.0f;
    float autoGrassMinSlope = 0.0f;
    float autoGrassMaxSlope = 35.0f;
    int autoGrassLayerFilter = -1;
    float autoGrassMinLayerWeight = 0.35f;
    float autoGrassDensity = 1.0f;
    float autoGrassNoiseStrength = 0.35f;
    bool autoGrassClearExisting = true;

    int selectedTreeProto = 0;
    int treeBrushDensity = 3;
    float treeMinSpacing = 3.0f;

    int autoPropCount = 250;
    float autoPropMinSpacing = 4.0f;
    float autoPropMinHeight = 0.0f;
    float autoPropMaxHeight = 200.0f;
    float autoPropMinSlope = 0.0f;
    float autoPropMaxSlope = 35.0f;
    int autoPropLayerFilter = -1;
    float autoPropMinLayerWeight = 0.35f;
    int autoPropSeed = 1337;
    bool autoPropClearExisting = false;
};

class TerrainInspectors
{
public:
    static void Draw(Scene& scene, entt::entity selectedEntity);

    static TerrainEditorToolState& GetToolState();
    static bool IsBrushModeActive(Scene& scene, entt::entity selectedEntity);

    static void DrawViewportModeBar(Engine* engine,
                                    const ImVec2& displayPos,
                                    const ImVec2& displaySize,
                                    bool& outMouseOverBar);

    static void HandleViewportBrush(Engine* engine,
                                    const ImVec2& displayPos,
                                    const ImVec2& displaySize,
                                    bool isBlockedByUI);

    static Entity CreateTerrainEntityWithNewAsset(Scene& scene, const glm::vec3& position = glm::vec3(0.0f));
    static bool SaveDirtyTerrainAssets(Scene& scene);
};

} // namespace rv
