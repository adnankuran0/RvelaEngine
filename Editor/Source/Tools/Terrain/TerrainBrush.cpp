#include "editorpch.h"
#include "TerrainBrush.h"
#include "Commands/CommandHistory.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cmath>

namespace rv {

namespace {
TerrainEditorToolState s_ToolState;
ActiveBrushStroke s_ActiveStroke;
std::mt19937 s_BrushRng{ std::random_device{}() };

float Hash2D(int x, int y, int seed)
{
    uint32_t h = static_cast<uint32_t>(x) * 374761393u
               + static_cast<uint32_t>(y) * 668265263u
               + static_cast<uint32_t>(seed) * 1442695041u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h ^= (h >> 16u);
    return static_cast<float>(h & 0x00FFFFFFu) / static_cast<float>(0x00FFFFFFu);
}

float ValueNoise2D(float x, float y, int seed)
{
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float tx = x - static_cast<float>(xi);
    float ty = y - static_cast<float>(yi);
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);

    float n00 = Hash2D(xi, yi, seed);
    float n10 = Hash2D(xi + 1, yi, seed);
    float n01 = Hash2D(xi, yi + 1, seed);
    float n11 = Hash2D(xi + 1, yi + 1, seed);
    return glm::mix(glm::mix(n00, n10, tx), glm::mix(n01, n11, tx), ty) * 2.0f - 1.0f;
}

float ComputeFBMNoise2D(float x, float y, int seed)
{
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    for (int i = 0; i < 4; ++i)
    {
        sum += amp * ValueNoise2D(x * freq, y * freq, seed + i * 101);
        freq *= 2.03f;
        amp *= 0.5f;
    }
    return sum;
}

float SampleBrushMaskBilinear(const BrushAlphaMask& mask, float u01, float v01)
{
    if (mask.width == 0 || mask.height == 0 || u01 < 0.0f || u01 > 1.0f || v01 < 0.0f || v01 > 1.0f)
        return 0.0f;

    const float fx = u01 * static_cast<float>(mask.width - 1);
    const float fy = v01 * static_cast<float>(mask.height - 1);
    const uint32_t x0 = static_cast<uint32_t>(fx);
    const uint32_t y0 = static_cast<uint32_t>(fy);
    const uint32_t x1 = std::min(x0 + 1, mask.width - 1);
    const uint32_t y1 = std::min(y0 + 1, mask.height - 1);
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const float a00 = mask.alpha[static_cast<size_t>(y0) * mask.width + x0];
    const float a10 = mask.alpha[static_cast<size_t>(y0) * mask.width + x1];
    const float a01 = mask.alpha[static_cast<size_t>(y1) * mask.width + x0];
    const float a11 = mask.alpha[static_cast<size_t>(y1) * mask.width + x1];
    return glm::mix(glm::mix(a00, a10, tx), glm::mix(a01, a11, tx), ty);
}

std::vector<float> ExtractSubRectFromBuffer(const std::vector<float>& fullBuffer, uint32_t res, const TerrainDirtyRect& rect)
{
    if (!rect.valid || fullBuffer.size() != static_cast<size_t>(res) * res)
        return {};

    const uint32_t w = rect.maxX - rect.minX + 1;
    const uint32_t h = rect.maxZ - rect.minZ + 1;
    std::vector<float> out(static_cast<size_t>(w) * h);
    for (uint32_t z = 0; z < h; ++z)
    {
        const size_t srcOffset = static_cast<size_t>(rect.minZ + z) * res + rect.minX;
        const size_t dstOffset = static_cast<size_t>(z) * w;
        std::copy_n(fullBuffer.data() + srcOffset, w, out.data() + dstOffset);
    }
    return out;
}

std::vector<uint8_t> ExtractSubRectBytes(const std::vector<uint8_t>& fullBuffer, uint32_t res, uint32_t channels, const TerrainDirtyRect& rect)
{
    if (!rect.valid || fullBuffer.size() != static_cast<size_t>(res) * res * channels)
        return {};

    const uint32_t w = rect.maxX - rect.minX + 1;
    const uint32_t h = rect.maxZ - rect.minZ + 1;
    std::vector<uint8_t> out(static_cast<size_t>(w) * h * channels);
    for (uint32_t z = 0; z < h; ++z)
    {
        const size_t srcOffset = (static_cast<size_t>(rect.minZ + z) * res + rect.minX) * channels;
        const size_t dstOffset = static_cast<size_t>(z) * w * channels;
        std::copy_n(fullBuffer.data() + srcOffset, static_cast<size_t>(w) * channels, out.data() + dstOffset);
    }
    return out;
}
}

void ActiveBrushStroke::Reset()
{
    active = false;
    mode = TerrainToolTab::None;
    scene = nullptr;
    terrainUUID = AssetUUID::Invalid();
    entity = entt::null;
    hasLastHit = false;
    initialHeights.clear();
    initialHoles.clear();
    heightRect.Clear();
    holeRect.Clear();
    initialSplat0.clear();
    initialSplat1.clear();
    splatRect.Clear();
    initialFolliage.clear();
    folliageRect.Clear();
    propEdits.clear();
}

TerrainEditorToolState& TerrainBrush::GetToolState() { return s_ToolState; }
ActiveBrushStroke& TerrainBrush::GetActiveStroke() { return s_ActiveStroke; }
std::mt19937& TerrainBrush::GetRng() { return s_BrushRng; }

float BrushDabSampler::Sample(float dx, float dz) const
{
    if (!mask)
    {
        const float distSq = dx * dx + dz * dz;
        if (distSq >= radius * radius)
            return 0.0f;
        return TerrainBrush::ComputeFalloffWeight(std::sqrt(distSq), radius, falloff);
    }

    float lx = dx;
    float lz = dz;
    if (hasRotation)
    {
        lx = dx * cosRot + dz * sinRot;
        lz = -dx * sinRot + dz * cosRot;
    }
    const float u01 = 0.5f + 0.5f * (lx * invRadius);
    const float v01 = 0.5f + 0.5f * (lz * invRadius);
    return SampleBrushMaskBilinear(*mask, u01, v01);
}

float TerrainBrush::FBMNoise2D(float x, float y, int seed)
{
    return ComputeFBMNoise2D(x, y, seed);
}

float TerrainBrush::ComputeFalloffWeight(float dist, float radius, float falloff)
{
    if (radius <= 1e-4f || dist >= radius)
        return 0.0f;

    float normDist = dist / radius;
    float innerStart = std::clamp(1.0f - falloff, 0.0f, 0.999f);
    if (normDist <= innerStart)
        return 1.0f;

    float t = std::clamp((normDist - innerStart) / std::max(1.0f - innerStart, 1e-4f), 0.0f, 1.0f);
    float inv = 1.0f - t;
    return inv * inv * (3.0f - 2.0f * inv);
}

BrushDabSampler TerrainBrush::MakeBrushDabSampler(float localRadius, const BrushAlphaMask* mask)
{

    BrushDabSampler sampler;
    sampler.radius = localRadius;
    sampler.invRadius = (localRadius > 1e-4f) ? (1.0f / localRadius) : 0.0f;
    sampler.falloff = s_ToolState.brushFalloff;
    if (mask)
    {
        sampler.mask = mask;
        float rotRad = glm::radians(s_ToolState.brushRotationDeg);
        if (s_ToolState.brushRandomRotation)
        {
            std::uniform_real_distribution<float> rotDist(0.0f, 6.28318530718f);
            rotRad = rotDist(s_BrushRng);
        }
        sampler.hasRotation = (std::abs(rotRad) > 1e-5f);
        if (sampler.hasRotation)
        {
            sampler.cosRot = std::cos(rotRad);
            sampler.sinRot = std::sin(rotRad);
        }
    }
    return sampler;
}

void TerrainBrush::BeginBrushStroke(Scene& scene, TerrainAsset& asset, entt::entity entity)
{
    s_ActiveStroke.Reset();
    s_ActiveStroke.active = true;
    s_ActiveStroke.mode = s_ToolState.activeTab;
    s_ActiveStroke.sculptTool = s_ToolState.sculptTool;
    s_ActiveStroke.terrainUUID = asset.GetUUID();
    s_ActiveStroke.entity = entity;
    s_ActiveStroke.scene = &scene;

    switch (s_ToolState.activeTab)
    {
    case TerrainToolTab::Sculpt:
        if (s_ToolState.sculptTool == TerrainSculptTool::Hole)
            s_ActiveStroke.initialHoles = asset.GetHoleMask();
        else
            s_ActiveStroke.initialHeights = asset.GetHeights();
        break;
    case TerrainToolTab::Paint:
        s_ActiveStroke.initialSplat0 = asset.GetSplatMap(0);
        s_ActiveStroke.initialSplat1 = asset.GetSplatMap(1);
        break;
    case TerrainToolTab::Folliage:
        if (!asset.GetGrassPrototypes().empty())
        {
            s_ActiveStroke.folliageProtoIndex = std::min(
                static_cast<size_t>(std::max(0, s_ToolState.selectedFolliageProto)),
                asset.GetGrassPrototypes().size() - 1);
            s_ActiveStroke.initialFolliage = asset.GetGrassDensityMap(s_ActiveStroke.folliageProtoIndex);
        }
        break;
    default:
        break;
    }
}

void TerrainBrush::CommitBrushStroke(Scene& scene)
{
    if (!s_ActiveStroke.active)
        return;

    if (s_ActiveStroke.scene != &scene)
    {
        s_ActiveStroke.Reset();
        return;
    }

    auto asset = AssetManager::Get().GetAsset<TerrainAsset>(s_ActiveStroke.terrainUUID);
    if (asset)
    {
        switch (s_ActiveStroke.mode)
        {
        case TerrainToolTab::Sculpt:
        {
            if (s_ActiveStroke.sculptTool == TerrainSculptTool::Hole && s_ActiveStroke.holeRect.valid)
            {
                const uint32_t quads = asset->GetQuadCountPerSide();
                auto beforeSub = ExtractSubRectBytes(s_ActiveStroke.initialHoles, quads, 1, s_ActiveStroke.holeRect);
                auto afterSub = TerrainHeightStrokeCommand::CaptureHoleSubRect(*asset, s_ActiveStroke.holeRect);
                if (!beforeSub.empty() && beforeSub != afterSub)
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainHeightStrokeCommand>(
                        s_ActiveStroke.terrainUUID,
                        TerrainDirtyRect{}, std::vector<float>{}, std::vector<float>{},
                        s_ActiveStroke.holeRect, std::move(beforeSub), std::move(afterSub),
                        "Paint Terrain Holes"));
                    scene.SetDirty(true);
                }
            }
            else if (s_ActiveStroke.heightRect.valid)
            {
                const uint32_t res = asset->GetHeightResolution();
                auto beforeSub = ExtractSubRectFromBuffer(s_ActiveStroke.initialHeights, res, s_ActiveStroke.heightRect);
                auto afterSub = TerrainHeightStrokeCommand::CaptureHeightSubRect(*asset, s_ActiveStroke.heightRect);
                if (!beforeSub.empty() && beforeSub != afterSub)
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainHeightStrokeCommand>(
                        s_ActiveStroke.terrainUUID,
                        s_ActiveStroke.heightRect,
                        std::move(beforeSub),
                        std::move(afterSub),
                        TerrainDirtyRect{}, std::vector<uint8_t>{}, std::vector<uint8_t>{},
                        "Sculpt Terrain"));
                    scene.SetDirty(true);
                }
            }
            break;
        }
        case TerrainToolTab::Paint:
        {
            if (s_ActiveStroke.splatRect.valid)
            {
                const uint32_t res = asset->GetSplatResolution();
                auto before0 = ExtractSubRectBytes(s_ActiveStroke.initialSplat0, res, 4, s_ActiveStroke.splatRect);
                auto before1 = ExtractSubRectBytes(s_ActiveStroke.initialSplat1, res, 4, s_ActiveStroke.splatRect);
                auto after0 = TerrainSplatStrokeCommand::CaptureSplatSubRect(*asset, 0, s_ActiveStroke.splatRect);
                auto after1 = TerrainSplatStrokeCommand::CaptureSplatSubRect(*asset, 1, s_ActiveStroke.splatRect);
                if (!before0.empty() && (before0 != after0 || before1 != after1))
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainSplatStrokeCommand>(
                        s_ActiveStroke.terrainUUID,
                        s_ActiveStroke.splatRect,
                        std::move(before0), std::move(before1),
                        std::move(after0), std::move(after1),
                        "Paint Terrain Layers"));
                    scene.SetDirty(true);
                }
            }
            break;
        }
        case TerrainToolTab::Folliage:
        {
            if (s_ActiveStroke.folliageRect.valid && s_ActiveStroke.folliageProtoIndex < asset->GetGrassPrototypes().size())
            {
                const uint32_t res = asset->GetGrassResolution();
                auto beforeD = ExtractSubRectBytes(s_ActiveStroke.initialFolliage, res, 1, s_ActiveStroke.folliageRect);
                auto afterD = TerrainFolliageStrokeCommand::CaptureFolliageSubRect(*asset, s_ActiveStroke.folliageProtoIndex, s_ActiveStroke.folliageRect);
                if (!beforeD.empty() && beforeD != afterD)
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainFolliageStrokeCommand>(
                        s_ActiveStroke.terrainUUID,
                        s_ActiveStroke.folliageProtoIndex,
                        s_ActiveStroke.folliageRect,
                        std::move(beforeD),
                        std::move(afterD),
                        "Paint Terrain Folliage"));
                    scene.SetDirty(true);
                }
            }
            break;
        }
        case TerrainToolTab::Props:
        {
            if (!s_ActiveStroke.propEdits.empty())
            {
                CommandHistory::Get().RecordApplied(std::make_unique<TerrainPropBrushCommand>(
                    s_ActiveStroke.terrainUUID, std::move(s_ActiveStroke.propEdits)));
                scene.SetDirty(true);
            }
            break;
        }
        default:
            break;
        }
    }

    s_ActiveStroke.Reset();
}


void TerrainBrush::Apply(TerrainAsset& asset, const glm::vec3& hitLocal, float radius, float dt,
                         bool invert, const BrushAlphaMask* mask)
{
    if (!s_ActiveStroke.active) return;
    switch (s_ToolState.activeTab)
    {
    case TerrainToolTab::Sculpt:
        Sculpt(asset, hitLocal, radius, dt, invert, mask);
        break;
    case TerrainToolTab::Paint:
        Paint(asset, hitLocal, radius, dt, invert, mask);
        break;
    case TerrainToolTab::Folliage:
        PaintFoliage(asset, hitLocal, radius, dt, invert, mask);
        break;
    case TerrainToolTab::Props:
        if (s_ActiveStroke.hasLastHit)
        {
            const glm::vec3 delta = hitLocal - s_ActiveStroke.lastHitLocal;
            if (s_ToolState.singleProp || glm::length(glm::vec2(delta.x, delta.z)) <
                std::max(0.05f, radius * s_ToolState.brushSpacing)) return;
        }
        PlaceProps(asset, hitLocal, radius, invert);
        break;
    default:
        return;
    }
    s_ActiveStroke.lastHitLocal = hitLocal;
    s_ActiveStroke.hasLastHit = true;
}

}
