#pragma once

#include "Commands/TerrainCommands.h"
#include <entt/entt.h>
#include <glm/glm.hpp>
#include <random>
#include <vector>

namespace rv {

class Scene;

enum class TerrainToolTab : int
{
    None = 0,
    Sculpt,
    Paint,
    Folliage,
    Props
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
    float brushRotationDeg = 0.0f;
    bool brushRandomRotation = false;
    AssetUUID customBrushMaskUUID = AssetUUID::Invalid();

    float flattenTargetNormHeight = 0.15f;
    bool rampHasStart = false;
    glm::vec3 rampStartLocal{ 0.0f };
    float noiseFrequency = 0.06f;
    int noiseSeed = 1337;

    int selectedLayer = 0;
    float paintTargetWeight = 1.0f;

    int selectedFolliageProto = 0;
    float folliageTargetDensity = 1.0f;

    int selectedPropProto = 0;
    bool singleProp = false;
    int propBrushDensity = 3;
    float propMinSpacing = 3.0f;
};

struct BrushAlphaMask
{
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<float> alpha;
};

struct BrushDabSampler
{
    float radius = 1.0f;
    float invRadius = 1.0f;
    float falloff = 0.55f;
    float cosRot = 1.0f;
    float sinRot = 0.0f;
    bool hasRotation = false;
    const BrushAlphaMask* mask = nullptr;

    float Sample(float dx, float dz) const;
};

struct ActiveBrushStroke
{
    bool active = false;
    TerrainToolTab mode = TerrainToolTab::None;
    TerrainSculptTool sculptTool = TerrainSculptTool::RaiseLower;
    AssetUUID terrainUUID = AssetUUID::Invalid();
    entt::entity entity = entt::null;
    const Scene* scene = nullptr;

    glm::vec3 lastHitLocal{ 0.0f };
    bool hasLastHit = false;

    std::vector<float> initialHeights;
    std::vector<uint8_t> initialHoles;
    TerrainDirtyRect heightRect;
    TerrainDirtyRect holeRect;

    std::vector<uint8_t> initialSplat0;
    std::vector<uint8_t> initialSplat1;
    TerrainDirtyRect splatRect;

    size_t folliageProtoIndex = 0;
    std::vector<uint8_t> initialFolliage;
    TerrainDirtyRect folliageRect;

    std::vector<TerrainPropEdit> propEdits;

    void Reset();
};

class TerrainBrush
{
public:
    static TerrainEditorToolState& GetToolState();
    static ActiveBrushStroke& GetActiveStroke();
    static void FillLayer(Scene& scene, TerrainAsset& asset, int selected);
    static void FillFoliage(Scene& scene, TerrainAsset& asset, int selected);
    static void ClearProps(Scene& scene, TerrainAsset& asset, int selected);
    static void RandomizeProps(Scene& scene, TerrainAsset& asset, int selected);
    static void BeginBrushStroke(Scene& scene, TerrainAsset& asset, entt::entity entity);
    static void CommitBrushStroke(Scene& scene);
    static void Apply(TerrainAsset& asset, const glm::vec3& hitLocal, float radius, float dt,
                      bool invert, const BrushAlphaMask* mask);
    static float ComputeFalloffWeight(float dist, float radius, float falloff);

private:
    static std::mt19937& GetRng();
    static BrushDabSampler MakeBrushDabSampler(float localRadius, const BrushAlphaMask* mask);
    static float FBMNoise2D(float x, float y, int seed);
    static void Sculpt(TerrainAsset&, const glm::vec3&, float, float, bool, const BrushAlphaMask*);
    static void Paint(TerrainAsset&, const glm::vec3&, float, float, bool, const BrushAlphaMask*);
    static void PaintFoliage(TerrainAsset&, const glm::vec3&, float, float, bool, const BrushAlphaMask*);
    static void PlaceProps(TerrainAsset&, const glm::vec3&, float, bool);
};

}
