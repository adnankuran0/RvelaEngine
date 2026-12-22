#include "editorpch.h"
#include "TerrainBrushController.h"
#include "TerrainSculptTool.h"
#include "TerrainPaintTool.h"
#include "TerrainFolliageTool.h"
#include "InspectorUIUtils.h"
#include "ImGui/imgui.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Core/ProjectManager.h"
#include "EditorUtils.h"
#include "GUI/Style.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "AssetImporters/TerrainSerializer.h"
#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"
#include "Renderer/TerrainCache.h"
#include "Render/EditorCamera.h"
#include "Scene/Scene.h"
#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TransformComponent.h"
#include <GLFW/glfw3.h>
#include "stb/stb_image.h"
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace rv {

namespace {

TerrainEditorToolState s_ToolState;
ActiveBrushStroke s_ActiveStroke;
std::mt19937 s_BrushRng{ 0x9E3779B9u };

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

void UploadBrushPreviewTexture(BrushAlphaMask& mask)
{
    if (mask.width == 0 || mask.height == 0 || mask.alpha.empty())
        return;

    if (mask.previewTex == 0)
        glGenTextures(1, &mask.previewTex);

    std::vector<uint8_t> rgba(static_cast<size_t>(mask.width) * mask.height * 4);
    for (size_t i = 0; i < mask.alpha.size(); ++i)
    {
        const uint8_t v = static_cast<uint8_t>(std::clamp(std::round(mask.alpha[i] * 255.0f), 0.0f, 255.0f));
        rgba[i * 4 + 0] = v;
        rgba[i * 4 + 1] = v;
        rgba[i * 4 + 2] = v;
        rgba[i * 4 + 3] = 255u;
    }

    glBindTexture(GL_TEXTURE_2D, mask.previewTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8,
        static_cast<GLsizei>(mask.width), static_cast<GLsizei>(mask.height),
        0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data()
    );
    glBindTexture(GL_TEXTURE_2D, 0);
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

struct CustomBrushMaskCache
{
    BrushAlphaMask mask;
    AssetUUID uuid = AssetUUID::Invalid();

    ~CustomBrushMaskCache()
    {
        if (glfwGetCurrentContext() != nullptr && mask.previewTex != 0)
            glDeleteTextures(1, &mask.previewTex);
        mask.previewTex = 0;
    }

    bool HasMask() const
    {
        return !mask.alpha.empty() && mask.width > 0 && mask.height > 0;
    }

    void EnsureLoaded(const AssetUUID& targetUUID)
    {
        if (targetUUID == uuid)
            return;

        uuid = targetUUID;
        mask.width = 0;
        mask.height = 0;
        mask.alpha.clear();
        if (mask.previewTex != 0)
        {
            glDeleteTextures(1, &mask.previewTex);
            mask.previewTex = 0;
        }

        if (!targetUUID.IsValid())
            return;

        const std::filesystem::path path = AssetManager::Get().GetRegistry().GetPath(targetUUID);
        if (path.empty())
            return;

        int w = 0;
        int h = 0;
        int channels = 0;
        stbi_uc* pixels = stbi_load(path.string().c_str(), &w, &h, &channels, 4);
        if (!pixels || w <= 0 || h <= 0)
        {
            if (pixels) stbi_image_free(pixels);
            return;
        }

        const size_t pixelCount = static_cast<size_t>(w) * static_cast<size_t>(h);
        uint8_t minAlpha = 255u;
        for (size_t i = 0; i < pixelCount; ++i)
            minAlpha = std::min(minAlpha, pixels[i * 4 + 3]);

        const bool useAlphaChannel = (minAlpha < 250u);
        mask.width = static_cast<uint32_t>(w);
        mask.height = static_cast<uint32_t>(h);
        mask.alpha.resize(pixelCount);

        for (size_t i = 0; i < pixelCount; ++i)
        {
            if (useAlphaChannel)
            {
                mask.alpha[i] = static_cast<float>(pixels[i * 4 + 3]) / 255.0f;
            }
            else
            {
                const float r = static_cast<float>(pixels[i * 4 + 0]);
                const float g = static_cast<float>(pixels[i * 4 + 1]);
                const float b = static_cast<float>(pixels[i * 4 + 2]);
                mask.alpha[i] = std::clamp((0.299f * r + 0.587f * g + 0.114f * b) / 255.0f, 0.0f, 1.0f);
            }
        }

        stbi_image_free(pixels);
        UploadBrushPreviewTexture(mask);
    }
};

CustomBrushMaskCache s_CustomBrushMask;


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
} // namespace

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
    initialProps.clear();
    propsModified = false;
}

TerrainEditorToolState& TerrainBrushController::GetToolState() { return s_ToolState; }
ActiveBrushStroke& TerrainBrushController::GetActiveStroke() { return s_ActiveStroke; }
std::mt19937& TerrainBrushController::GetRng() { return s_BrushRng; }

float BrushDabSampler::Sample(float dx, float dz) const
{
    if (!mask)
    {
        const float distSq = dx * dx + dz * dz;
        if (distSq >= radius * radius)
            return 0.0f;
        return TerrainBrushController::ComputeFalloffWeight(std::sqrt(distSq), radius, falloff);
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

float TerrainBrushController::FBMNoise2D(float x, float y, int seed)
{
    return ComputeFBMNoise2D(x, y, seed);
}

float TerrainBrushController::ComputeFalloffWeight(float dist, float radius, float falloff)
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

BrushDabSampler TerrainBrushController::MakeBrushDabSampler(float localRadius)
{
    s_CustomBrushMask.EnsureLoaded(s_ToolState.customBrushMaskUUID);

    BrushDabSampler sampler;
    sampler.radius = localRadius;
    sampler.invRadius = (localRadius > 1e-4f) ? (1.0f / localRadius) : 0.0f;
    sampler.falloff = s_ToolState.brushFalloff;
    if (s_CustomBrushMask.HasMask())
    {
        sampler.mask = &s_CustomBrushMask.mask;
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

AssetUUID TerrainBrushController::ResolveAssetUUIDFromPath(const std::string& pathStr)
{
    if (pathStr.empty())
        return AssetUUID::Invalid();

    auto& assetReg = AssetManager::Get().GetRegistry();
    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
    if (!uuid.IsValid())
        uuid = assetReg.GetUUID(pathStr);
    if (!uuid.IsValid())
    {
        std::filesystem::path p(pathStr);
        if (std::filesystem::exists(p))
            uuid = assetReg.GetOrCreateMeta(p).uuid;
    }
    return uuid;
}

std::string TerrainBrushController::FormatAssetSlotName(const AssetUUID& uuid, const char* emptyHint)
{
    if (!uuid.IsValid())
        return emptyHint;

    std::string fn = EditorUtils::GetAssetFileName(uuid);
    if (!fn.empty())
        return fn;

    auto p = AssetManager::Get().GetRegistry().GetPath(uuid);
    if (!p.empty())
        return p.filename().string();

    return uuid.ToString().substr(0, 8) + "...";
}

AssetUUID TerrainBrushController::ResolvePrefabDropUUID(const std::string& pathStr)
{
    if (pathStr.find('#') != std::string::npos)
        return AssetUUID::Invalid();

    std::string lower = pathStr;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.ends_with(".rprefab"))
        return ResolveAssetUUIDFromPath(pathStr);

    if (lower.ends_with(".glb") || lower.ends_with(".gltf") || lower.ends_with(".fbx") || lower.ends_with(".obj"))
    {
        std::filesystem::path candidate(pathStr);
        candidate.replace_extension(".rprefab");
        std::error_code ec;
        if (std::filesystem::exists(candidate, ec))
            return ResolveAssetUUIDFromPath(candidate.string());
    }
    return AssetUUID::Invalid();
}

bool TerrainBrushController::IsTextureAssetPath(const std::string& p)
{
    std::string lower = p;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.ends_with(".png") || lower.ends_with(".jpg") || lower.ends_with(".jpeg") ||
           lower.ends_with(".tga") || lower.ends_with(".hdr") || lower.ends_with(".rtex") ||
           lower.ends_with(".texture");
}

bool TerrainBrushController::IsMeshAssetPath(const std::string& p)
{
    std::string lower = p;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.ends_with(".rmesh") || lower.ends_with(".mesh") || lower.find('#') != std::string::npos ||
           lower.ends_with(".glb") || lower.ends_with(".gltf") || lower.ends_with(".fbx") || lower.ends_with(".obj");
}

bool TerrainBrushController::IsMaterialAssetPath(const std::string& p)
{
    std::string lower = p;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.ends_with(".rmat") || lower.ends_with(".material") || lower.find('#') != std::string::npos;
}

std::filesystem::path TerrainBrushController::MakeUniqueTerrainPath(const std::filesystem::path& dir, const std::string& baseName)
{
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    std::filesystem::path candidate = dir / (baseName + ".rterrain");
    if (!std::filesystem::exists(candidate, ec))
        return candidate;

    for (int i = 1; i < 10000; ++i)
    {
        candidate = dir / (baseName + "_" + std::to_string(i) + ".rterrain");
        if (!std::filesystem::exists(candidate, ec))
            return candidate;
    }
    return dir / (baseName + "_new.rterrain");
}

bool TerrainBrushController::SaveSingleTerrainAsset(const Ref<TerrainAsset>& asset)
{
    if (!asset)
        return false;

    auto& assetReg = AssetManager::Get().GetRegistry();
    std::filesystem::path path = assetReg.GetPath(asset->GetUUID());
    if (path.empty())
    {
        std::filesystem::path baseDir = ProjectManager::IsProjectLoaded()
            ? (ProjectManager::GetAssetDirectory() / "Terrains")
            : assetReg.GetAssetDir();
        if (baseDir.empty())
            baseDir = std::filesystem::current_path();
        path = MakeUniqueTerrainPath(baseDir, "Terrain");
    }

    if (TerrainSerializer::Save(asset, path, &assetReg))
    {
        assetReg.RegisterPath(asset->GetUUID(), path);
        EditorUtils::ClearAssetFileNameCache();
        return true;
    }
    return false;
}

void TerrainBrushController::BeginBrushStroke(Scene& scene, TerrainAsset& asset, entt::entity entity)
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
    case TerrainToolTab::Props:
        s_ActiveStroke.initialProps = asset.GetTreeInstances();
        break;
    default:
        break;
    }
}

void TerrainBrushController::CommitBrushStroke(Scene& scene)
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
            if (s_ActiveStroke.propsModified)
            {
                CommandHistory::Get().Execute(std::make_unique<TerrainPropStrokeCommand>(
                    s_ActiveStroke.terrainUUID,
                    std::move(s_ActiveStroke.initialProps),
                    asset->GetTreeInstances(),
                    "Paint Terrain Props"));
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

bool TerrainBrushController::DrawLayerTextureFilterCombo(TerrainAsset& asset)
{
    const char* filterOptions[] = {
        "Default (Project)",
        "Nearest",
        "Linear",
        "Nearest Mipmap",
        "Linear Mipmap"
    };
    int currentFilter = static_cast<int>(asset.GetLayerTextureFilter());
    UI::PropertyLabel("Texture Filter");
    if (ImGui::Combo("##TerrainLayerFilter", &currentFilter, filterOptions, IM_ARRAYSIZE(filterOptions)))
    {
        asset.SetLayerTextureFilter(static_cast<TextureFilter>(currentFilter));
        return true;
    }
    return false;
}

void TerrainBrushController::DrawCommonBrushSettings()
{
    if (UI::BeginPropertyTable("TerrainBrushTable"))
    {
        UI::PropertyLabel("Radius");
        ImGui::DragFloat("##BrushRadius", &s_ToolState.brushRadius, 0.25f, 0.5f, 150.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Strength");
        ImGui::DragFloat("##BrushStrength", &s_ToolState.brushStrength, 0.01f, 0.02f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Falloff");
        ImGui::DragFloat("##BrushFalloff", &s_ToolState.brushFalloff, 0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        UI::EndPropertyTable();
    }
}

void TerrainBrushController::DrawBrushMask()
{
    if (ImGui::CollapsingHeader("Brush Mask") && UI::BeginPropertyTable("TerrainBrushMask"))
    {
        s_CustomBrushMask.EnsureLoaded(s_ToolState.customBrushMaskUUID);
        UI::PropertyLabel("Alpha Mask");
        if (DrawAssetDropField("CustomBrushMask", s_ToolState.customBrushMaskUUID, "Circle (Drop Mask)", IsTextureAssetPath))
            s_CustomBrushMask.EnsureLoaded(s_ToolState.customBrushMaskUUID);

        if (s_CustomBrushMask.HasMask())
        {
            if (s_CustomBrushMask.mask.previewTex != 0)
            {
                UI::PropertyLabel("Mask Preview");
                ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(s_CustomBrushMask.mask.previewTex)), ImVec2(48.0f, 48.0f));
            }

            UI::PropertyLabel("Mask Rotation");
            ImGui::DragFloat("##BrushRot", &s_ToolState.brushRotationDeg, 1.0f, 0.0f, 360.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);

            UI::PropertyLabel("Random Rotation");
            ImGui::Checkbox("##BrushRandRot", &s_ToolState.brushRandomRotation);
        }

        UI::EndPropertyTable();
    }
}

bool TerrainBrushController::IsBrushModeActive(const Scene& scene, entt::entity terrain)
{
    if (scene.GetState() != SceneState::EDIT || terrain == entt::null || s_ToolState.activeTab == TerrainToolTab::None)
        return false;
    const auto& reg = scene.GetRegistry();
    if (!reg.valid(terrain) || !reg.all_of<TerrainComponent, TransformComponent>(terrain) || !scene.IsEntityActive(terrain))
        return false;

    return reg.get<TerrainComponent>(terrain).terrainAssetUUID.IsValid();
}

void TerrainBrushController::HandleViewportBrush(Engine* engine,
                                                 entt::entity terrain,
                                                 const ImVec2& displayPos,
                                                 const ImVec2& displaySize,
                                                 bool isBlockedByUI)
{
    auto ClearPreview = []() {
        TerrainBrushPreview off;
        off.active = false;
        TerrainCache::Get().SetBrushPreview(off);
    };

    if (!engine)
    {
        s_ActiveStroke.Reset();
        ClearPreview();
        return;
    }

    Scene& scene = engine->GetActiveScene();
    if (!IsBrushModeActive(scene, terrain))
    {
        if (s_ActiveStroke.active)
            CommitBrushStroke(scene);
        ClearPreview();
        return;
    }

    auto& reg = scene.GetRegistry();
    auto& tc = reg.get<TerrainComponent>(terrain);
    auto& tr = reg.get<TransformComponent>(terrain);
    Ref<TerrainAsset> asset = tc.GetTerrainAsset();
    EditorCamera* cam = dynamic_cast<EditorCamera*>(engine->GetCameraOverride());
    if (!asset || !asset->IsValid() || !cam || displaySize.x <= 1.0f || displaySize.y <= 1.0f)
    {
        if (s_ActiveStroke.active)
            CommitBrushStroke(scene);
        ClearPreview();
        return;
    }

    if (s_ActiveStroke.active && (s_ActiveStroke.scene != &scene || s_ActiveStroke.entity != terrain ||
        s_ActiveStroke.terrainUUID != asset->GetUUID() || s_ActiveStroke.mode != s_ToolState.activeTab ||
        s_ActiveStroke.sculptTool != s_ToolState.sculptTool || !ImGui::IsMouseDown(ImGuiMouseButton_Left)))
        CommitBrushStroke(scene);

    if ((ImGui::IsWindowFocused() || ImGui::IsWindowHovered()) && !ImGui::GetIO().WantTextInput)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket))
            s_ToolState.brushRadius = std::max(0.5f, s_ToolState.brushRadius * 0.85f);
        if (ImGui::IsKeyPressed(ImGuiKey_RightBracket))
            s_ToolState.brushRadius = std::min(250.0f, s_ToolState.brushRadius * 1.18f);
    }

    ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool inViewport = mousePos.x >= displayPos.x && mousePos.x <= (displayPos.x + displaySize.x) &&
                            mousePos.y >= displayPos.y && mousePos.y <= (displayPos.y + displaySize.y);

    if (!inViewport || isBlockedByUI || !ImGui::IsWindowHovered() || ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
        ImGui::IsPopupOpen(static_cast<const char*>(nullptr), ImGuiPopupFlags_AnyPopupId))
    {
        ClearPreview();
        return;
    }

    const float mouseX = mousePos.x - displayPos.x;
    const float mouseY = mousePos.y - displayPos.y;
    const float ndcX = (2.0f * mouseX) / displaySize.x - 1.0f;
    const float ndcY = 1.0f - (2.0f * mouseY) / displaySize.y;

    const glm::mat4 invVP = glm::inverse(cam->GetProjectionMatrix() * cam->GetViewMatrix());
    const glm::vec4 nearPt = invVP * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    const glm::vec4 farPt = invVP * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
    if (std::abs(nearPt.w) < 1e-6f || std::abs(farPt.w) < 1e-6f)
    {
        ClearPreview();
        return;
    }

    const glm::vec3 rayOriginWorld = glm::vec3(nearPt) / nearPt.w;
    const glm::vec3 rayEndWorld = glm::vec3(farPt) / farPt.w;
    const glm::vec3 rayDirWorld = glm::normalize(rayEndWorld - rayOriginWorld);

    const glm::mat4 worldMat = tr.GetWorldMatrix();
    const glm::mat4 invWorld = glm::inverse(worldMat);
    const glm::vec3 rayOriginLocal = glm::vec3(invWorld * glm::vec4(rayOriginWorld, 1.0f));
    const glm::vec3 rayDirLocalUnnorm = glm::vec3(invWorld * glm::vec4(rayDirWorld, 0.0f));
    const float dirLen = glm::length(rayDirLocalUnnorm);
    if (dirLen < 1e-6f)
    {
        ClearPreview();
        return;
    }
    const glm::vec3 rayDirLocal = rayDirLocalUnnorm / dirLen;

    float hitTLocal = 0.0f;
    glm::vec3 hitLocal(0.0f);
    const bool ignoreHoles = (s_ToolState.activeTab == TerrainToolTab::Sculpt && s_ToolState.sculptTool == TerrainSculptTool::Hole);
    if (!asset->RaycastLocal(rayOriginLocal, rayDirLocal, 15000.0f, hitTLocal, hitLocal, ignoreHoles))
    {
        ClearPreview();
        return;
    }

    const glm::vec3 hitWorld = glm::vec3(worldMat * glm::vec4(hitLocal, 1.0f));
    const glm::vec3 worldScale = glm::max(glm::abs(tr.GetWorldScale()), glm::vec3(1e-3f));
    const float avgScaleXZ = 0.5f * (worldScale.x + worldScale.z);
    const float localBrushRadius = s_ToolState.brushRadius / avgScaleXZ;

    const bool shiftDown = ImGui::GetIO().KeyShift;
    const bool ctrlDown = ImGui::GetIO().KeyCtrl;

    TerrainBrushPreview preview;
    preview.active = true;
    preview.targetEntity = terrain;
    preview.worldPos = hitWorld;
    preview.radius = s_ToolState.brushRadius;
    preview.falloff = s_ToolState.brushFalloff;
    if (shiftDown)
        preview.color = glm::vec4(1.0f, 0.35f, 0.25f, 0.90f);
    else if (s_ToolState.activeTab == TerrainToolTab::Paint)
        preview.color = glm::vec4(0.25f, 0.90f, 0.55f, 0.88f);
    else if (s_ToolState.activeTab == TerrainToolTab::Folliage || s_ToolState.activeTab == TerrainToolTab::Props)
        preview.color = glm::vec4(0.45f, 0.95f, 0.25f, 0.88f);
    else
        preview.color = glm::vec4(0.18f, 0.75f, 1.0f, 0.90f);
    TerrainCache::Get().SetBrushPreview(preview);

    if (ctrlDown && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        if (s_ToolState.activeTab == TerrainToolTab::Sculpt)
        {
            if (s_ToolState.sculptTool == TerrainSculptTool::Flatten)
            {
                s_ToolState.flattenTargetNormHeight = std::clamp(
                    hitLocal.y / std::max(asset->GetMaxHeight(), 1e-3f), 0.0f, 1.0f);
                return;
            }
            if (s_ToolState.sculptTool == TerrainSculptTool::Ramp)
            {
                s_ToolState.rampStartLocal = hitLocal;
                s_ToolState.rampHasStart = true;
                return;
            }
        }
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ctrlDown)
        BeginBrushStroke(scene, *asset, terrain);

    if (s_ActiveStroke.active && ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 1.0f / 240.0f, 0.05f);
        const float stepThreshold = std::max(0.05f, localBrushRadius * s_ToolState.brushSpacing);
        bool shouldApply = !s_ActiveStroke.hasLastHit;
        if (s_ActiveStroke.hasLastHit)
        {
            float moved = glm::length(glm::vec2(hitLocal.x - s_ActiveStroke.lastHitLocal.x,
                                                hitLocal.z - s_ActiveStroke.lastHitLocal.z));
            if (s_ToolState.activeTab == TerrainToolTab::Props)
                shouldApply = (moved >= stepThreshold);
            else
                shouldApply = true;
        }

        if (shouldApply)
        {
            switch (s_ToolState.activeTab)
            {
            case TerrainToolTab::Sculpt:
                TerrainSculptToolUI::ApplyDab(*asset, hitLocal, localBrushRadius, dt, shiftDown);
                break;
            case TerrainToolTab::Paint:
                TerrainPaintTool::ApplyDab(*asset, hitLocal, localBrushRadius, dt, shiftDown);
                break;
            case TerrainToolTab::Folliage:
                TerrainFolliageTool::ApplyFolliageDab(*asset, hitLocal, localBrushRadius, dt, shiftDown);
                break;
            case TerrainToolTab::Props:
                TerrainFolliageTool::ApplyPropDab(*asset, hitLocal, localBrushRadius, shiftDown);
                break;
            default:
                break;
            }
            s_ActiveStroke.lastHitLocal = hitLocal;
            s_ActiveStroke.hasLastHit = true;
        }
    }
}
} // namespace rv



