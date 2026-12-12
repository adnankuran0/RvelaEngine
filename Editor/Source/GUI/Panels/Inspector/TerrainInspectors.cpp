#include "editorpch.h"
#include "TerrainInspectors.h"
#include "InspectorUIUtils.h"
#include "ImGui/imgui.h"
#include "ImGui/ImGuizmo.h"

#include "Core/Engine.h"
#include "Core/Log.h"
#include "EditorSelection.h"
#include "EditorUtils.h"
#include "GUI/EditorFileDialog.h"
#include "GUI/Style.h"

#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Asset/Types/TerrainAsset.h"
#include "AssetImporters/TerrainSerializer.h"

#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"

#include "Renderer/TerrainCache.h"
#include "Renderer/EditorCamera.h"
#include <GLFW/glfw3.h>
#include "stb/stb_image.h"

#include "Scene/Components/TerrainComponent.h"
#include "Scene/Components/TerrainColliderComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Core/ProjectManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <random>
#include <unordered_map>
#include <unordered_set>

namespace rv {

namespace {

TerrainEditorToolState s_ToolState;

struct ActiveBrushStroke
{
    bool active = false;
    TerrainToolTab mode = TerrainToolTab::None;
    TerrainSculptTool sculptTool = TerrainSculptTool::RaiseLower;
    AssetUUID terrainUUID = AssetUUID::Invalid();
    entt::entity entity = entt::null;

    glm::vec3 lastHitLocal{ 0.0f };
    bool hasLastHit = false;

    std::vector<float> initialHeights;
    std::vector<uint8_t> initialHoles;
    TerrainDirtyRect heightRect;
    TerrainDirtyRect holeRect;

    std::vector<uint8_t> initialSplat0;
    std::vector<uint8_t> initialSplat1;
    TerrainDirtyRect splatRect;

    size_t grassProtoIndex = 0;
    std::vector<uint8_t> initialGrass;
    TerrainDirtyRect grassRect;

    std::vector<TerrainTreeInstance> initialTrees;
    bool treesModified = false;

    void Reset()
    {
        active = false;
        mode = TerrainToolTab::None;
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
        initialGrass.clear();
        grassRect.Clear();
        initialTrees.clear();
        treesModified = false;
    }
};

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

float FBMNoise2D(float x, float y, int seed)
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

float ComputeFalloffWeight(float dist, float radius, float falloff)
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

struct BrushAlphaMask
{
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<float> alpha;
    GLuint previewTex = 0;
};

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

struct BrushDabSampler
{
    float radius = 1.0f;
    float invRadius = 1.0f;
    float falloff = 0.55f;
    float cosRot = 1.0f;
    float sinRot = 0.0f;
    bool hasRotation = false;
    const BrushAlphaMask* mask = nullptr;

    float Sample(float dx, float dz) const
    {
        if (!mask)
        {
            const float distSq = dx * dx + dz * dz;
            if (distSq >= radius * radius)
                return 0.0f;
            return ComputeFalloffWeight(std::sqrt(distSq), radius, falloff);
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
};

BrushDabSampler MakeBrushDabSampler(float localRadius)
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

AssetUUID ResolveAssetUUIDFromPath(const std::string& pathStr)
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

std::string FormatAssetSlotName(const AssetUUID& uuid, const char* emptyHint)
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

template<typename ResolveFn>
bool DrawAssetDropFieldCustom(const char* id, AssetUUID& ioUUID, const char* emptyHint, ResolveFn&& resolvePath)
{
    bool changed = false;
    ImGui::PushID(id);

    const float clearBtnW = ioUUID.IsValid() ? 22.0f : 0.0f;
    const float slotW = std::max(40.0f, ImGui::GetContentRegionAvail().x - (ioUUID.IsValid() ? (clearBtnW + 4.0f) : 0.0f));
    std::string label = FormatAssetSlotName(ioUUID, emptyHint);

    ImGui::Button(label.c_str(), ImVec2(slotW, 22.0f));
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr(static_cast<const char*>(payload->Data));
            AssetUUID dropped = resolvePath(pathStr);
            if (dropped.IsValid() && dropped != ioUUID)
            {
                ioUUID = dropped;
                changed = true;
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (ioUUID.IsValid())
    {
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button("X", ImVec2(clearBtnW, 22.0f)))
        {
            ioUUID = AssetUUID::Invalid();
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Clear Asset");
    }

    ImGui::PopID();
    return changed;
}

template<typename FilterFn>
bool DrawAssetDropField(const char* id, AssetUUID& ioUUID, const char* emptyHint, FilterFn&& acceptPath)
{
    return DrawAssetDropFieldCustom(id, ioUUID, emptyHint, [&](const std::string& pathStr) -> AssetUUID {
        return acceptPath(pathStr) ? ResolveAssetUUIDFromPath(pathStr) : AssetUUID::Invalid();
    });
}

AssetUUID ResolvePrefabDropUUID(const std::string& pathStr)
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

bool IsTextureAssetPath(const std::string& p)
{
    std::string lower = p;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.ends_with(".png") || lower.ends_with(".jpg") || lower.ends_with(".jpeg") ||
           lower.ends_with(".tga") || lower.ends_with(".hdr") || lower.ends_with(".rtex") ||
           lower.ends_with(".texture");
}

bool IsMeshAssetPath(const std::string& p)
{
    std::string lower = p;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.ends_with(".rmesh") || lower.ends_with(".mesh") || lower.find('#') != std::string::npos ||
           lower.ends_with(".glb") || lower.ends_with(".gltf") || lower.ends_with(".fbx") || lower.ends_with(".obj");
}

bool IsMaterialAssetPath(const std::string& p)
{
    std::string lower = p;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.ends_with(".rmat") || lower.ends_with(".material") || lower.find('#') != std::string::npos;
}

std::filesystem::path MakeUniqueTerrainPath(const std::filesystem::path& dir, const std::string& baseName)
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

bool SaveSingleTerrainAsset(const Ref<TerrainAsset>& asset)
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

void ApplySculptDab(TerrainAsset& asset,
                    const glm::vec3& centerLocal,
                    float localRadius,
                    float dt,
                    bool shiftDown)
{
    const uint32_t res = asset.GetHeightResolution();
    const uint32_t quads = asset.GetQuadCountPerSide();
    if (res < 3 || quads == 0 || localRadius <= 1e-4f)
        return;

    const float worldW = std::max(asset.GetWorldWidth(), 1e-3f);
    const float worldL = std::max(asset.GetWorldLength(), 1e-3f);
    const float maxH = std::max(asset.GetMaxHeight(), 1e-3f);
    const BrushDabSampler sampler = MakeBrushDabSampler(localRadius);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    if (s_ToolState.sculptTool == TerrainSculptTool::Hole)
    {
        glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
        glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

        uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(quads)), 0.0f, static_cast<float>(quads - 1)));
        uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(quads)), 0.0f, static_cast<float>(quads - 1)));
        uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(quads)), 0.0f, static_cast<float>(quads - 1)));
        uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(quads)), 0.0f, static_cast<float>(quads - 1)));

        const bool makeHole = !shiftDown;
        bool modified = false;
        for (uint32_t z = minZ; z <= maxZ; ++z)
        {
            for (uint32_t x = minX; x <= maxX; ++x)
            {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(quads);
                float v = (static_cast<float>(z) + 0.5f) / static_cast<float>(quads);
                glm::vec2 cellXZ = asset.UVToLocalXZ(u, v);
                const bool hit = (sampler.mask != nullptr)
                    ? (sampler.Sample(cellXZ.x - centerLocal.x, cellXZ.y - centerLocal.z) >= 0.25f)
                    : (glm::length(cellXZ - glm::vec2(centerLocal.x, centerLocal.z)) <= localRadius);
                if (hit)
                {
                    if (asset.IsHoleCell(x, z) != makeHole)
                    {
                        asset.SetHoleCell(x, z, makeHole);
                        modified = true;
                    }
                }
            }
        }
        if (modified)
        {
            asset.MarkHolesDirty(minX, minZ, maxX, maxZ);
            s_ActiveStroke.holeRect.Expand(minX, minZ, maxX, maxZ);
        }
        return;
    }

    if (s_ToolState.sculptTool == TerrainSculptTool::Ramp)
    {
        if (!s_ToolState.rampHasStart)
            return;

        glm::vec2 startXZ(s_ToolState.rampStartLocal.x, s_ToolState.rampStartLocal.z);
        glm::vec2 endXZ(centerLocal.x, centerLocal.z);
        glm::vec2 seg = endXZ - startXZ;
        float segLenSq = glm::dot(seg, seg);
        if (segLenSq < 1e-4f)
            return;

        float startNormH = std::clamp(s_ToolState.rampStartLocal.y / maxH, 0.0f, 1.0f);
        float endNormH = std::clamp(centerLocal.y / maxH, 0.0f, 1.0f);

        float minLocalX = std::min(startXZ.x, endXZ.x) - localRadius;
        float maxLocalX = std::max(startXZ.x, endXZ.x) + localRadius;
        float minLocalZ = std::min(startXZ.y, endXZ.y) - localRadius;
        float maxLocalZ = std::max(startXZ.y, endXZ.y) + localRadius;

        glm::vec2 minUV = asset.LocalXZToUV(minLocalX, minLocalZ);
        glm::vec2 maxUV = asset.LocalXZToUV(maxLocalX, maxLocalZ);

        uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
        uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
        uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
        uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

        const float blendRate = std::clamp(s_ToolState.brushStrength * dt * 8.0f, 0.0f, 1.0f);
        for (uint32_t z = minZ; z <= maxZ; ++z)
        {
            float v = static_cast<float>(z) / static_cast<float>(res - 1);
            for (uint32_t x = minX; x <= maxX; ++x)
            {
                float u = static_cast<float>(x) / static_cast<float>(res - 1);
                glm::vec2 p = asset.UVToLocalXZ(u, v);
                float projT = std::clamp(glm::dot(p - startXZ, seg) / segLenSq, 0.0f, 1.0f);
                glm::vec2 closest = startXZ + seg * projT;
                float dist = glm::length(p - closest);
                float w = ComputeFalloffWeight(dist, localRadius, s_ToolState.brushFalloff);
                if (w <= 0.0f)
                    continue;

                float targetH = glm::mix(startNormH, endNormH, projT);
                float curH = asset.GetNormalizedHeightTexel(x, z);
                asset.SetNormalizedHeightTexel(x, z, glm::mix(curH, targetH, w * blendRate));
            }
        }
        asset.MarkHeightsDirty(minX, minZ, maxX, maxZ);
        s_ActiveStroke.heightRect.Expand(minX, minZ, maxX, maxZ);
        return;
    }

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    std::vector<float> smoothCopy;
    uint32_t smoothW = 0;
    if (s_ToolState.sculptTool == TerrainSculptTool::Smooth)
    {
        uint32_t sMinX = (minX > 0) ? (minX - 1) : 0;
        uint32_t sMinZ = (minZ > 0) ? (minZ - 1) : 0;
        uint32_t sMaxX = std::min(maxX + 1, res - 1);
        uint32_t sMaxZ = std::min(maxZ + 1, res - 1);
        smoothW = sMaxX - sMinX + 1;
        uint32_t smoothH = sMaxZ - sMinZ + 1;
        smoothCopy.resize(static_cast<size_t>(smoothW) * smoothH);
        for (uint32_t z = 0; z < smoothH; ++z)
        {
            for (uint32_t x = 0; x < smoothW; ++x)
            {
                smoothCopy[static_cast<size_t>(z) * smoothW + x] = asset.GetNormalizedHeightTexel(sMinX + x, sMinZ + z);
            }
        }
    }

    const uint32_t sMinX = (minX > 0) ? (minX - 1) : 0;
    const uint32_t sMinZ = (minZ > 0) ? (minZ - 1) : 0;

    for (uint32_t z = minZ; z <= maxZ; ++z)
    {
        float v = static_cast<float>(z) / static_cast<float>(res - 1);
        for (uint32_t x = minX; x <= maxX; ++x)
        {
            float u = static_cast<float>(x) / static_cast<float>(res - 1);
            glm::vec2 p = asset.UVToLocalXZ(u, v);
            float w = sampler.Sample(p.x - centerLocal.x, p.y - centerLocal.z);
            if (w <= 0.0f)
                continue;

            float curH = asset.GetNormalizedHeightTexel(x, z);
            float nextH = curH;

            switch (s_ToolState.sculptTool)
            {
            case TerrainSculptTool::RaiseLower:
            {
                float dir = shiftDown ? -1.0f : 1.0f;
                float worldDelta = dir * s_ToolState.brushStrength * (localRadius * 0.6f + 4.0f) * dt;
                nextH = curH + (worldDelta / maxH) * w;
                break;
            }
            case TerrainSculptTool::Smooth:
            {
                float sum = 0.0f;
                float count = 0.0f;
                for (int dz = -1; dz <= 1; ++dz)
                {
                    int nz = std::clamp(static_cast<int>(z) + dz, static_cast<int>(sMinZ), static_cast<int>(std::min(maxZ + 1, res - 1)));
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        int nx = std::clamp(static_cast<int>(x) + dx, static_cast<int>(sMinX), static_cast<int>(std::min(maxX + 1, res - 1)));
                        float kernelW = (dx == 0 && dz == 0) ? 4.0f : ((dx == 0 || dz == 0) ? 2.0f : 1.0f);
                        sum += smoothCopy[static_cast<size_t>(nz - sMinZ) * smoothW + (nx - sMinX)] * kernelW;
                        count += kernelW;
                    }
                }
                float avg = (count > 0.0f) ? (sum / count) : curH;
                float alpha = std::clamp(w * s_ToolState.brushStrength * dt * 10.0f, 0.0f, 1.0f);
                nextH = glm::mix(curH, avg, alpha);
                break;
            }
            case TerrainSculptTool::Flatten:
            {
                float alpha = std::clamp(w * s_ToolState.brushStrength * dt * 10.0f, 0.0f, 1.0f);
                nextH = glm::mix(curH, s_ToolState.flattenTargetNormHeight, alpha);
                break;
            }
            case TerrainSculptTool::Noise:
            {
                float dir = shiftDown ? -1.0f : 1.0f;
                float n = FBMNoise2D((p.x + worldW * 0.5f) * s_ToolState.noiseFrequency,
                                     (p.y + worldL * 0.5f) * s_ToolState.noiseFrequency,
                                     s_ToolState.noiseSeed);
                float worldDelta = dir * n * s_ToolState.brushStrength * (localRadius * 0.5f + 3.0f) * dt;
                nextH = curH + (worldDelta / maxH) * w;
                break;
            }
            default:
                break;
            }

            asset.SetNormalizedHeightTexel(x, z, std::clamp(nextH, 0.0f, 1.0f));
        }
    }

    asset.MarkHeightsDirty(minX, minZ, maxX, maxZ);
    s_ActiveStroke.heightRect.Expand(minX, minZ, maxX, maxZ);
}

void ApplyPaintDab(TerrainAsset& asset,
                   const glm::vec3& centerLocal,
                   float localRadius,
                   float dt,
                   bool shiftDown)
{
    const uint32_t res = asset.GetSplatResolution();
    if (res == 0 || localRadius <= 1e-4f)
        return;

    const int targetLayer = std::clamp(s_ToolState.selectedLayer, 0, static_cast<int>(MAX_TERRAIN_LAYERS) - 1);
    if (!asset.GetLayer(targetLayer).enabled)
    {
        asset.GetLayerMutable(targetLayer).enabled = true;
        asset.MarkLayersDirty();
    }

    const BrushDabSampler sampler = MakeBrushDabSampler(localRadius);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    auto& splat0 = asset.GetSplatMapMutable(0);
    auto& splat1 = asset.GetSplatMapMutable(1);
    const float desiredWeight = shiftDown ? 0.0f : s_ToolState.paintTargetWeight;

    for (uint32_t z = minZ; z <= maxZ; ++z)
    {
        float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = minX; x <= maxX; ++x)
        {
            float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            glm::vec2 p = asset.UVToLocalXZ(u, v);
            float falloffW = sampler.Sample(p.x - centerLocal.x, p.y - centerLocal.z);
            if (falloffW <= 0.0f)
                continue;

            const size_t baseIdx = (static_cast<size_t>(z) * res + x) * 4;
            std::array<float, 8> weights{};
            for (int c = 0; c < 4; ++c)
            {
                weights[c] = static_cast<float>(splat0[baseIdx + c]) / 255.0f;
                weights[4 + c] = static_cast<float>(splat1[baseIdx + c]) / 255.0f;
            }

            float alpha = std::clamp(falloffW * s_ToolState.brushStrength * dt * 12.0f, 0.0f, 1.0f);
            float newTargetW = glm::mix(weights[targetLayer], desiredWeight, alpha);
            weights[targetLayer] = std::clamp(newTargetW, 0.0f, 1.0f);

            float otherSum = 0.0f;
            for (int i = 0; i < 8; ++i)
            {
                if (i != targetLayer)
                    otherSum += weights[i];
            }

            float remaining = std::max(0.0f, 1.0f - weights[targetLayer]);
            if (otherSum > 1e-5f)
            {
                float scale = remaining / otherSum;
                for (int i = 0; i < 8; ++i)
                {
                    if (i != targetLayer)
                        weights[i] *= scale;
                }
            }
            else if (remaining > 1e-5f)
            {
                int fallbackLayer = (targetLayer == 0) ? 1 : 0;
                weights[fallbackLayer] = remaining;
            }

            for (int c = 0; c < 4; ++c)
            {
                splat0[baseIdx + c] = static_cast<uint8_t>(std::clamp(std::round(weights[c] * 255.0f), 0.0f, 255.0f));
                splat1[baseIdx + c] = static_cast<uint8_t>(std::clamp(std::round(weights[4 + c] * 255.0f), 0.0f, 255.0f));
            }
        }
    }

    asset.MarkSplatsDirty(minX, minZ, maxX, maxZ);
    s_ActiveStroke.splatRect.Expand(minX, minZ, maxX, maxZ);
}

void ApplyGrassDab(TerrainAsset& asset,
                   const glm::vec3& centerLocal,
                   float localRadius,
                   float dt,
                   bool shiftDown)
{
    const uint32_t res = asset.GetGrassResolution();
    if (res == 0 || asset.GetGrassPrototypes().empty() || localRadius <= 1e-4f)
        return;

    const size_t protoIdx = std::min(static_cast<size_t>(std::max(0, s_ToolState.selectedGrassProto)),
                                     asset.GetGrassPrototypes().size() - 1);

    const BrushDabSampler sampler = MakeBrushDabSampler(localRadius);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    glm::vec2 minUV = asset.LocalXZToUV(centerLocal.x - boundRadius, centerLocal.z - boundRadius);
    glm::vec2 maxUV = asset.LocalXZToUV(centerLocal.x + boundRadius, centerLocal.z + boundRadius);

    uint32_t minX = static_cast<uint32_t>(std::clamp(std::floor(minUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t minZ = static_cast<uint32_t>(std::clamp(std::floor(minUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxX = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.x * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));
    uint32_t maxZ = static_cast<uint32_t>(std::clamp(std::ceil(maxUV.y * static_cast<float>(res - 1)), 0.0f, static_cast<float>(res - 1)));

    auto& density = asset.GetGrassDensityMapMutable(protoIdx);
    const float desired = shiftDown ? 0.0f : s_ToolState.grassTargetDensity;

    for (uint32_t z = minZ; z <= maxZ; ++z)
    {
        float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = minX; x <= maxX; ++x)
        {
            float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            glm::vec2 p = asset.UVToLocalXZ(u, v);
            float w = sampler.Sample(p.x - centerLocal.x, p.y - centerLocal.z);
            if (w <= 0.0f)
                continue;

            size_t idx = static_cast<size_t>(z) * res + x;
            float cur = static_cast<float>(density[idx]) / 255.0f;
            float alpha = std::clamp(w * s_ToolState.brushStrength * dt * 12.0f, 0.0f, 1.0f);
            float next = glm::mix(cur, desired, alpha);
            density[idx] = static_cast<uint8_t>(std::clamp(std::round(next * 255.0f), 0.0f, 255.0f));
        }
    }

    asset.MarkGrassDirty();
    s_ActiveStroke.grassRect.Expand(minX, minZ, maxX, maxZ);
}

void ApplyTreeDab(TerrainAsset& asset,
                  const glm::vec3& centerLocal,
                  float localRadius,
                  bool shiftDown)
{
    if (asset.GetTreePrototypes().empty() || localRadius <= 1e-4f)
        return;

    const uint32_t protoIdx = static_cast<uint32_t>(std::clamp(
        s_ToolState.selectedTreeProto, 0, static_cast<int>(asset.GetTreePrototypes().size()) - 1));
    const auto& proto = asset.GetTreePrototypes()[protoIdx];

    auto& instances = asset.GetTreeInstancesMutable();
    const float radiusSq = localRadius * localRadius;

    if (shiftDown)
    {
        size_t beforeCount = instances.size();
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            glm::vec2 instXZ = asset.UVToLocalXZ(inst.normalizedXZ.x, inst.normalizedXZ.y);
            glm::vec2 d = instXZ - glm::vec2(centerLocal.x, centerLocal.z);
            return glm::dot(d, d) <= radiusSq;
        }), instances.end());

        if (instances.size() != beforeCount)
        {
            asset.MarkTreesDirty();
            s_ActiveStroke.treesModified = true;
        }
        return;
    }

    std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
    const float minSpacingSq = s_ToolState.treeMinSpacing * s_ToolState.treeMinSpacing;
    const int attempts = std::max(1, s_ToolState.treeBrushDensity);
    bool addedAny = false;

    for (int i = 0; i < attempts; ++i)
    {
        float r = std::sqrt(unitDist(s_BrushRng)) * localRadius;
        float angle = unitDist(s_BrushRng) * 6.28318530718f;
        glm::vec2 candidateXZ(centerLocal.x + std::cos(angle) * r,
                              centerLocal.z + std::sin(angle) * r);

        glm::vec2 uv = asset.LocalXZToUV(candidateXZ.x, candidateXZ.y);
        if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
            continue;
        if (asset.IsHoleAtUV(uv.x, uv.y))
            continue;

        bool tooClose = false;
        for (const auto& existing : instances)
        {
            glm::vec2 exXZ = asset.UVToLocalXZ(existing.normalizedXZ.x, existing.normalizedXZ.y);
            glm::vec2 diff = exXZ - candidateXZ;
            if (glm::dot(diff, diff) < minSpacingSq)
            {
                tooClose = true;
                break;
            }
        }
        if (tooClose)
            continue;

        TerrainTreeInstance inst;
        inst.normalizedXZ = uv;
        inst.prototypeIndex = protoIdx;
        const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
        inst.rotationY = (rotRand > 0.001f) ? (unitDist(s_BrushRng) * 6.28318530718f * rotRand) : 0.0f;
        const float minS = std::min(proto.minScale, proto.maxScale);
        const float maxS = std::max(proto.minScale, proto.maxScale);
        const float midS = 0.5f * (minS + maxS);
        const float sampledS = glm::mix(minS, maxS, unitDist(s_BrushRng));
        inst.scale = glm::mix(midS, sampledS, std::clamp(proto.scaleRandomness, 0.0f, 1.0f));
        inst.verticalOffset = 0.0f;

        instances.push_back(inst);
        addedAny = true;
    }

    if (addedAny)
    {
        asset.MarkTreesDirty();
        s_ActiveStroke.treesModified = true;
    }
}

void AutoPopulateGrass(Scene& scene, TerrainAsset& asset, size_t protoIdx)
{
    const uint32_t res = asset.GetGrassResolution();
    if (res == 0 || protoIdx >= asset.GetGrassPrototypes().size())
        return;

    const float minH = std::min(s_ToolState.autoGrassMinHeight, s_ToolState.autoGrassMaxHeight);
    const float maxH = std::max(s_ToolState.autoGrassMinHeight, s_ToolState.autoGrassMaxHeight);
    const float minSlope = std::min(s_ToolState.autoGrassMinSlope, s_ToolState.autoGrassMaxSlope);
    const float maxSlope = std::max(s_ToolState.autoGrassMinSlope, s_ToolState.autoGrassMaxSlope);
    const int layerFilter = s_ToolState.autoGrassLayerFilter;
    const float minLayerWeight = std::clamp(s_ToolState.autoGrassMinLayerWeight, 0.0f, 1.0f);
    const float targetDensity = std::clamp(s_ToolState.autoGrassDensity, 0.0f, 1.0f);
    const float noiseStrength = std::clamp(s_ToolState.autoGrassNoiseStrength, 0.0f, 1.0f);
    const float maxTerrainH = asset.GetMaxHeight();

    auto before = asset.GetGrassDensityMap(protoIdx);
    auto& dst = asset.GetGrassDensityMapMutable(protoIdx);
    if (dst.size() != static_cast<size_t>(res) * res)
        return;

    for (uint32_t z = 0; z < res; ++z)
    {
        const float v = (res > 1) ? (static_cast<float>(z) / static_cast<float>(res - 1)) : 0.5f;
        for (uint32_t x = 0; x < res; ++x)
        {
            const float u = (res > 1) ? (static_cast<float>(x) / static_cast<float>(res - 1)) : 0.5f;
            const size_t idx = static_cast<size_t>(z) * res + x;
            const float prev = static_cast<float>(dst[idx]) / 255.0f;

            float density = 0.0f;
            if (!asset.IsHoleAtUV(u, v))
            {
                const float worldY = asset.SampleNormalizedHeight(u, v) * maxTerrainH;
                if (worldY >= minH && worldY <= maxH)
                {
                    const glm::vec2 localXZ = asset.UVToLocalXZ(u, v);
                    const glm::vec3 n = asset.GetLocalNormalAt(localXZ.x, localXZ.y);
                    const float slopeDeg = glm::degrees(std::acos(std::clamp(n.y, -1.0f, 1.0f)));
                    if (slopeDeg >= minSlope && slopeDeg <= maxSlope)
                    {
                        float layerFactor = 1.0f;
                        if (layerFilter >= 0)
                        {
                            const float w = asset.SampleLayerWeightAtUV(u, v, layerFilter);
                            layerFactor = (w >= minLayerWeight) ? w : 0.0f;
                        }

                        if (layerFactor > 0.0f)
                        {
                            float noiseFactor = 1.0f;
                            if (noiseStrength > 0.001f)
                            {
                                const float fbm = 0.5f + 0.5f * FBMNoise2D(localXZ.x * 0.05f, localXZ.y * 0.05f, static_cast<int>(protoIdx * 97 + 13));
                                noiseFactor = glm::mix(1.0f, std::clamp(fbm * 1.25f, 0.0f, 1.0f), noiseStrength);
                            }
                            density = std::clamp(targetDensity * layerFactor * noiseFactor, 0.0f, 1.0f);
                        }
                    }
                }
            }

            const float outVal = s_ToolState.autoGrassClearExisting ? density : std::max(prev, density);
            dst[idx] = static_cast<uint8_t>(std::clamp(std::round(outVal * 255.0f), 0.0f, 255.0f));
        }
    }

    if (dst != before)
    {
        TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
        asset.MarkGrassDirty();
        CommandHistory::Get().Execute(std::make_unique<TerrainGrassStrokeCommand>(
            asset.GetUUID(), protoIdx, fullRect,
            std::move(before), dst, "Auto Populate Grass"));
        scene.SetDirty(true);
    }
}

void AutoPopulateProps(Scene& scene, TerrainAsset& asset, uint32_t protoIdx)
{
    const auto& protos = asset.GetTreePrototypes();
    if (protoIdx >= protos.size())
        return;

    const auto& proto = protos[protoIdx];
    const float worldW = asset.GetWorldWidth();
    const float worldL = asset.GetWorldLength();
    const float maxTerrainH = asset.GetMaxHeight();
    if (worldW <= 1e-3f || worldL <= 1e-3f)
        return;

    const float minH = std::min(s_ToolState.autoPropMinHeight, s_ToolState.autoPropMaxHeight);
    const float maxH = std::max(s_ToolState.autoPropMinHeight, s_ToolState.autoPropMaxHeight);
    const float minSlope = std::min(s_ToolState.autoPropMinSlope, s_ToolState.autoPropMaxSlope);
    const float maxSlope = std::max(s_ToolState.autoPropMinSlope, s_ToolState.autoPropMaxSlope);
    const int layerFilter = s_ToolState.autoPropLayerFilter;
    const float minLayerWeight = std::clamp(s_ToolState.autoPropMinLayerWeight, 0.0f, 1.0f);
    const float minSpacing = std::max(0.25f, s_ToolState.autoPropMinSpacing);
    const float minSpacingSq = minSpacing * minSpacing;
    const int targetCount = std::max(1, s_ToolState.autoPropCount);

    auto before = asset.GetTreeInstances();
    auto& instances = asset.GetTreeInstancesMutable();

    if (s_ToolState.autoPropClearExisting)
    {
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            return inst.prototypeIndex == protoIdx;
        }), instances.end());
    }

    const float cellSize = minSpacing;
    auto MakeCellKey = [](int cx, int cz) -> uint64_t {
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
    };

    std::unordered_map<uint64_t, std::vector<glm::vec2>> spatialGrid;
    spatialGrid.reserve(instances.size() + static_cast<size_t>(targetCount));
    for (const auto& ex : instances)
    {
        const glm::vec2 exXZ = asset.UVToLocalXZ(ex.normalizedXZ.x, ex.normalizedXZ.y);
        const int cx = static_cast<int>(std::floor(exXZ.x / cellSize));
        const int cz = static_cast<int>(std::floor(exXZ.y / cellSize));
        spatialGrid[MakeCellKey(cx, cz)].push_back(exXZ);
    }

    std::mt19937 rng(static_cast<uint32_t>(s_ToolState.autoPropSeed) + protoIdx * 9973u);
    std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);

    const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
    const float minS = std::min(proto.minScale, proto.maxScale);
    const float maxS = std::max(proto.minScale, proto.maxScale);
    const float midS = 0.5f * (minS + maxS);
    const float scaleRand = std::clamp(proto.scaleRandomness, 0.0f, 1.0f);

    const int maxAttempts = std::min(targetCount * 16, 200000);
    int placed = 0;

    for (int attempt = 0; attempt < maxAttempts && placed < targetCount; ++attempt)
    {
        const float u = unitDist(rng);
        const float v = unitDist(rng);
        if (asset.IsHoleAtUV(u, v))
            continue;

        const float worldY = asset.SampleNormalizedHeight(u, v) * maxTerrainH;
        if (worldY < minH || worldY > maxH)
            continue;

        const glm::vec2 candidateXZ = asset.UVToLocalXZ(u, v);
        const glm::vec3 n = asset.GetLocalNormalAt(candidateXZ.x, candidateXZ.y);
        const float slopeDeg = glm::degrees(std::acos(std::clamp(n.y, -1.0f, 1.0f)));
        if (slopeDeg < minSlope || slopeDeg > maxSlope)
            continue;

        if (layerFilter >= 0 && asset.SampleLayerWeightAtUV(u, v, layerFilter) < minLayerWeight)
            continue;

        const int cx = static_cast<int>(std::floor(candidateXZ.x / cellSize));
        const int cz = static_cast<int>(std::floor(candidateXZ.y / cellSize));
        bool tooClose = false;
        for (int dz = -1; dz <= 1 && !tooClose; ++dz)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                auto it = spatialGrid.find(MakeCellKey(cx + dx, cz + dz));
                if (it == spatialGrid.end())
                    continue;
                for (const glm::vec2& p : it->second)
                {
                    const glm::vec2 d = p - candidateXZ;
                    if (glm::dot(d, d) < minSpacingSq)
                    {
                        tooClose = true;
                        break;
                    }
                }
                if (tooClose)
                    break;
            }
        }
        if (tooClose)
            continue;

        TerrainTreeInstance inst;
        inst.normalizedXZ = glm::vec2(u, v);
        inst.prototypeIndex = protoIdx;
        inst.rotationY = (rotRand > 0.001f) ? (unitDist(rng) * 6.28318530718f * rotRand) : 0.0f;
        const float sampledS = glm::mix(minS, maxS, unitDist(rng));
        inst.scale = glm::mix(midS, sampledS, scaleRand);
        inst.verticalOffset = 0.0f;

        instances.push_back(inst);
        spatialGrid[MakeCellKey(cx, cz)].push_back(candidateXZ);
        ++placed;
    }

    if (placed > 0 || s_ToolState.autoPropClearExisting)
    {
        asset.MarkTreesDirty();
        CommandHistory::Get().Execute(std::make_unique<TerrainTreeStrokeCommand>(
            asset.GetUUID(), std::move(before), instances, "Auto Populate Props"));
        scene.SetDirty(true);
    }
}

void BeginBrushStroke(TerrainAsset& asset, entt::entity entity)
{
    s_ActiveStroke.Reset();
    s_ActiveStroke.active = true;
    s_ActiveStroke.mode = s_ToolState.activeTab;
    s_ActiveStroke.sculptTool = s_ToolState.sculptTool;
    s_ActiveStroke.terrainUUID = asset.GetUUID();
    s_ActiveStroke.entity = entity;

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
    case TerrainToolTab::Grass:
        if (!asset.GetGrassPrototypes().empty())
        {
            s_ActiveStroke.grassProtoIndex = std::min(
                static_cast<size_t>(std::max(0, s_ToolState.selectedGrassProto)),
                asset.GetGrassPrototypes().size() - 1);
            s_ActiveStroke.initialGrass = asset.GetGrassDensityMap(s_ActiveStroke.grassProtoIndex);
        }
        break;
    case TerrainToolTab::Trees:
        s_ActiveStroke.initialTrees = asset.GetTreeInstances();
        break;
    default:
        break;
    }
}

void CommitBrushStroke(Scene& scene)
{
    if (!s_ActiveStroke.active)
        return;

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
        case TerrainToolTab::Grass:
        {
            if (s_ActiveStroke.grassRect.valid && s_ActiveStroke.grassProtoIndex < asset->GetGrassPrototypes().size())
            {
                const uint32_t res = asset->GetGrassResolution();
                auto beforeD = ExtractSubRectBytes(s_ActiveStroke.initialGrass, res, 1, s_ActiveStroke.grassRect);
                auto afterD = TerrainGrassStrokeCommand::CaptureGrassSubRect(*asset, s_ActiveStroke.grassProtoIndex, s_ActiveStroke.grassRect);
                if (!beforeD.empty() && beforeD != afterD)
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainGrassStrokeCommand>(
                        s_ActiveStroke.terrainUUID,
                        s_ActiveStroke.grassProtoIndex,
                        s_ActiveStroke.grassRect,
                        std::move(beforeD),
                        std::move(afterD),
                        "Paint Terrain Grass"));
                    scene.SetDirty(true);
                }
            }
            break;
        }
        case TerrainToolTab::Trees:
        {
            if (s_ActiveStroke.treesModified)
            {
                CommandHistory::Get().Execute(std::make_unique<TerrainTreeStrokeCommand>(
                    s_ActiveStroke.terrainUUID,
                    std::move(s_ActiveStroke.initialTrees),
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

bool DrawLayerTextureFilterCombo(TerrainAsset& asset)
{
    const char* filterOptions[] = {
        "Default (Project)",
        "Nearest",
        "Linear",
        "Nearest Mipmap",
        "Linear Mipmap"
    };
    int currentFilter = static_cast<int>(asset.GetLayerTextureFilter());
    UI::PropertyLabel("Layer Texture Filter");
    if (ImGui::Combo("##TerrainLayerFilter", &currentFilter, filterOptions, IM_ARRAYSIZE(filterOptions)))
    {
        asset.SetLayerTextureFilter(static_cast<TextureFilter>(currentFilter));
        return true;
    }
    return false;
}

void DrawCommonBrushSliders()
{
    s_CustomBrushMask.EnsureLoaded(s_ToolState.customBrushMaskUUID);

    if (UI::BeginPropertyTable("TerrainBrushTable"))
    {
        UI::PropertyLabel("Brush Radius");
        ImGui::SliderFloat("##BrushRadius", &s_ToolState.brushRadius, 0.5f, 150.0f, "%.1f m");

        UI::PropertyLabel("Brush Falloff");
        ImGui::SliderFloat("##BrushFalloff", &s_ToolState.brushFalloff, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Brush Strength");
        ImGui::SliderFloat("##BrushStrength", &s_ToolState.brushStrength, 0.02f, 2.0f, "%.2f");

        UI::PropertyLabel("Stroke Spacing");
        ImGui::SliderFloat("##BrushSpacing", &s_ToolState.brushSpacing, 0.05f, 1.0f, "%.2f");

        UI::PropertyLabel("Alpha Mask");
        if (DrawAssetDropField("CustomBrushMask", s_ToolState.customBrushMaskUUID, "Circle (Drop Alpha Mask)", IsTextureAssetPath))
            s_CustomBrushMask.EnsureLoaded(s_ToolState.customBrushMaskUUID);

        if (s_CustomBrushMask.HasMask())
        {
            if (s_CustomBrushMask.mask.previewTex != 0)
            {
                UI::PropertyLabel("Mask Preview");
                ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(s_CustomBrushMask.mask.previewTex)), ImVec2(48.0f, 48.0f));
            }

            UI::PropertyLabel("Mask Rotation");
            ImGui::SliderFloat("##BrushRot", &s_ToolState.brushRotationDeg, 0.0f, 360.0f, "%.0f deg");

            UI::PropertyLabel("Random Rotation");
            ImGui::Checkbox("##BrushRandRot", &s_ToolState.brushRandomRotation);
        }

        UI::EndPropertyTable();
    }
    ImGui::TextDisabled("Shortcuts: [ / ] Radius, Hold Shift for Inverse/Erase");
}

void DrawSculptTab(TerrainAsset& asset)
{
    ImGui::Spacing();
    const char* toolLabels[] = { "Raise / Lower", "Smooth", "Flatten", "Ramp", "Noise", "Hole" };
    float availW = ImGui::GetContentRegionAvail().x;
    float btnW = std::max(72.0f, (availW - 8.0f) / 3.0f);

    for (int i = 0; i < 6; ++i)
    {
        bool selected = (static_cast<int>(s_ToolState.sculptTool) == i);
        if (selected)
        {
            ImVec4 acc = GetAccentColor();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(acc.x, acc.y, acc.z, 0.75f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(acc.x, acc.y, acc.z, 0.90f));
        }

        if (ImGui::Button(toolLabels[i], ImVec2(btnW, 26.0f)))
            s_ToolState.sculptTool = static_cast<TerrainSculptTool>(i);

        if (selected)
            ImGui::PopStyleColor(2);

        if ((i % 3) != 2)
            ImGui::SameLine(0.0f, 4.0f);
    }

    ImGui::Spacing();
    DrawCommonBrushSliders();

    if (s_ToolState.sculptTool == TerrainSculptTool::Flatten)
    {
        ImGui::Spacing();
        if (UI::BeginPropertyTable("FlattenSettings"))
        {
            float worldTarget = s_ToolState.flattenTargetNormHeight * asset.GetMaxHeight();
            UI::PropertyLabel("Target Height");
            if (ImGui::SliderFloat("##FlattenWorldH", &worldTarget, 0.0f, asset.GetMaxHeight(), "%.2f m"))
            {
                s_ToolState.flattenTargetNormHeight = std::clamp(worldTarget / std::max(asset.GetMaxHeight(), 1e-3f), 0.0f, 1.0f);
            }
            UI::EndPropertyTable();
        }
        ImGui::TextDisabled("Tip: Ctrl + Left Click on terrain to sample target height.");
    }
    else if (s_ToolState.sculptTool == TerrainSculptTool::Ramp)
    {
        ImGui::Spacing();
        if (s_ToolState.rampHasStart)
        {
            ImGui::Text("Ramp Start: (%.1f, %.1f, %.1f)",
                s_ToolState.rampStartLocal.x, s_ToolState.rampStartLocal.y, s_ToolState.rampStartLocal.z);
            if (ImGui::SmallButton("Clear Start Point"))
                s_ToolState.rampHasStart = false;
        }
        else
        {
            ImGui::TextDisabled("Ctrl + Left Click on terrain to set Ramp start point, then drag to end.");
        }
    }
    else if (s_ToolState.sculptTool == TerrainSculptTool::Noise)
    {
        ImGui::Spacing();
        if (UI::BeginPropertyTable("NoiseSettings"))
        {
            UI::PropertyLabel("Frequency");
            ImGui::SliderFloat("##NoiseFreq", &s_ToolState.noiseFrequency, 0.005f, 0.5f, "%.3f");

            UI::PropertyLabel("Seed");
            ImGui::DragInt("##NoiseSeed", &s_ToolState.noiseSeed, 1.0f, 0, 999999);
            UI::EndPropertyTable();
        }
    }
}

void DrawPaintTab(Scene& scene, TerrainAsset& asset)
{
    ImGui::Spacing();
    DrawCommonBrushSliders();

    if (UI::BeginPropertyTable("PaintTargetWeightTable"))
    {
        UI::PropertyLabel("Target Opacity");
        ImGui::SliderFloat("##PaintTargetW", &s_ToolState.paintTargetWeight, 0.0f, 1.0f, "%.2f");

        if (DrawLayerTextureFilterCombo(asset))
            scene.SetDirty(true);

        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("Material Splat Layers");

    for (int i = 0; i < static_cast<int>(MAX_TERRAIN_LAYERS); ++i)
    {
        ImGui::PushID(i);
        TerrainLayer& layer = asset.GetLayerMutable(i);
        bool isSelected = (s_ToolState.selectedLayer == i);

        if (isSelected)
        {
            ImVec4 acc = GetAccentColor();
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(acc.x, acc.y, acc.z, 0.45f));
        }

        std::string headerLabel = std::to_string(i) + ": " + layer.name + (layer.enabled ? "" : " (Disabled)");
        bool clicked = ImGui::Selectable(headerLabel.c_str(), isSelected, ImGuiSelectableFlags_AllowItemOverlap);
        if (clicked)
            s_ToolState.selectedLayer = i;

        if (isSelected)
            ImGui::PopStyleColor();

        ImGui::PopID();
    }

    s_ToolState.selectedLayer = std::clamp(s_ToolState.selectedLayer, 0, static_cast<int>(MAX_TERRAIN_LAYERS) - 1);
    TerrainLayer& editLayer = asset.GetLayerMutable(s_ToolState.selectedLayer);

    ImGui::Spacing();
    if (ImGui::Button("Fill Terrain With Active Layer", ImVec2(-FLT_MIN, 24.0f)))
    {
        const uint32_t res = asset.GetSplatResolution();
        if (res > 0)
        {
            TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
            auto before0 = asset.GetSplatMap(0);
            auto before1 = asset.GetSplatMap(1);

            auto& dst0 = asset.GetSplatMapMutable(0);
            auto& dst1 = asset.GetSplatMapMutable(1);
            std::fill(dst0.begin(), dst0.end(), 0);
            std::fill(dst1.begin(), dst1.end(), 0);

            const size_t pixelCount = static_cast<size_t>(res) * res;
            if (s_ToolState.selectedLayer < 4)
            {
                for (size_t p = 0; p < pixelCount; ++p)
                    dst0[p * 4 + s_ToolState.selectedLayer] = 255;
            }
            else
            {
                int ch = s_ToolState.selectedLayer - 4;
                for (size_t p = 0; p < pixelCount; ++p)
                    dst1[p * 4 + ch] = 255;
            }

            editLayer.enabled = true;
            asset.MarkLayersDirty();
            asset.MarkAllSplatsDirty();

            CommandHistory::Get().Execute(std::make_unique<TerrainSplatStrokeCommand>(
                asset.GetUUID(), fullRect,
                std::move(before0), std::move(before1),
                asset.GetSplatMap(0), asset.GetSplatMap(1),
                "Fill Terrain Layer"));
            scene.SetDirty(true);
        }
    }

    ImGui::Spacing();
    ImGui::PushID(s_ToolState.selectedLayer + 100);
    bool layerChanged = false;
    if (UI::BeginPropertyTable("ActiveLayerProps"))
    {
        UI::PropertyLabel("Enabled");
        layerChanged |= ImGui::Checkbox("##LayerEnabled", &editLayer.enabled);

        UI::PropertyLabel("Name");
        char nameBuf[64]{};
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", editLayer.name.c_str());
        if (ImGui::InputText("##LayerName", nameBuf, sizeof(nameBuf)))
        {
            editLayer.name = nameBuf;
            layerChanged = true;
        }

        UI::PropertyLabel("Albedo Texture");
        layerChanged |= DrawAssetDropField("Albedo", editLayer.albedoTextureUUID, "Drop Albedo Texture", IsTextureAssetPath);

        UI::PropertyLabel("Normal Texture");
        layerChanged |= DrawAssetDropField("Normal", editLayer.normalTextureUUID, "Drop Normal Texture", IsTextureAssetPath);

        UI::PropertyLabel("Roughness Map");
        layerChanged |= DrawAssetDropField("Rough", editLayer.roughnessTextureUUID, "Drop Roughness Texture", IsTextureAssetPath);

        UI::PropertyLabel("Metallic Map");
        layerChanged |= DrawAssetDropField("Metal", editLayer.metallicTextureUUID, "Drop Metallic Texture", IsTextureAssetPath);

        UI::PropertyLabel("ARM Texture");
        layerChanged |= DrawAssetDropField("ARM", editLayer.armTextureUUID, "Drop ARM Texture", IsTextureAssetPath);

        UI::PropertyLabel("Height Map");
        layerChanged |= DrawAssetDropField("Height", editLayer.heightTextureUUID, "Drop Height Texture", IsTextureAssetPath);

        UI::PropertyLabel("Tint Color");
        layerChanged |= ImGui::ColorEdit4("##Tint", &editLayer.tintColor.x);

        UI::PropertyLabel("Tile Size (m)");
        layerChanged |= ImGui::DragFloat2("##TileSize", &editLayer.tileSize.x, 0.1f, 0.1f, 500.0f, "%.2f");

        UI::PropertyLabel("Tile Offset");
        layerChanged |= ImGui::DragFloat2("##TileOffset", &editLayer.tileOffset.x, 0.05f, -100.0f, 100.0f, "%.2f");

        UI::PropertyLabel("Normal Scale");
        layerChanged |= ImGui::SliderFloat("##NormScale", &editLayer.normalScale, 0.0f, 4.0f, "%.2f");

        UI::PropertyLabel("Roughness");
        layerChanged |= ImGui::SliderFloat("##RoughVal", &editLayer.roughness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Metallic");
        layerChanged |= ImGui::SliderFloat("##MetalVal", &editLayer.metallic, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Ambient Occlusion");
        layerChanged |= ImGui::SliderFloat("##AOVal", &editLayer.ao, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Height Blend");
        layerChanged |= ImGui::SliderFloat("##HBlend", &editLayer.heightBlendStrength, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Slope Triplanar");
        layerChanged |= ImGui::Checkbox("##UseTriplanar", &editLayer.useTriplanar);

        if (editLayer.useTriplanar)
        {
            UI::PropertyLabel("Triplanar Sharpness");
            layerChanged |= ImGui::SliderFloat("##TriSharp", &editLayer.triplanarSharpness, 1.0f, 16.0f, "%.1f");
        }

        UI::PropertyLabel("Auto Slope Placement");
        if (ImGui::Checkbox("##AutoSlope", &editLayer.autoBySlope))
        {
            if (editLayer.autoBySlope)
                editLayer.enabled = true;
            layerChanged = true;
        }

        if (editLayer.autoBySlope)
        {
            UI::PropertyLabel("Slope Range (deg)");
            layerChanged |= ImGui::DragFloatRange2("##AutoSlopeRange", &editLayer.minSlopeDeg, &editLayer.maxSlopeDeg, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

            UI::PropertyLabel("Slope Blend (deg)");
            layerChanged |= ImGui::SliderFloat("##AutoSlopeBlend", &editLayer.slopeBlendDeg, 0.5f, 35.0f, "%.1f deg");
        }

        UI::EndPropertyTable();
    }
    ImGui::PopID();

    if (layerChanged)
    {
        asset.RebuildDependencies();
        asset.MarkLayersDirty();
        scene.SetDirty(true);
    }
}

void DrawLayerFilterCombo(const char* id, const TerrainAsset& asset, int& ioLayer)
{
    std::string currentLabel = (ioLayer < 0)
        ? "All Layers"
        : (std::to_string(ioLayer) + ": " + asset.GetLayer(static_cast<size_t>(ioLayer)).name);
    if (ImGui::BeginCombo(id, currentLabel.c_str()))
    {
        if (ImGui::Selectable("All Layers", ioLayer < 0))
            ioLayer = -1;
        for (int li = 0; li < static_cast<int>(MAX_TERRAIN_LAYERS); ++li)
        {
            const auto& l = asset.GetLayer(static_cast<size_t>(li));
            std::string opt = std::to_string(li) + ": " + l.name + (l.enabled ? "" : " (Disabled)");
            if (ImGui::Selectable(opt.c_str(), ioLayer == li))
                ioLayer = li;
        }
        ImGui::EndCombo();
    }
}

void DrawGrassTab(Scene& scene, TerrainAsset& asset)
{
    ImGui::Spacing();
    DrawCommonBrushSliders();

    if (UI::BeginPropertyTable("GrassBrushExtra"))
    {
        UI::PropertyLabel("Target Density");
        ImGui::SliderFloat("##GrassTargetD", &s_ToolState.grassTargetDensity, 0.0f, 1.0f, "%.2f");
        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();

    const auto& protos = asset.GetGrassPrototypes();
    if (ImGui::Button("+ Add Grass Prototype", ImVec2(-FLT_MIN, 24.0f)))
    {
        if (protos.size() < MAX_TERRAIN_GRASS_PROTOTYPES)
        {
            TerrainGrassPrototype proto;
            proto.name = "Grass " + std::to_string(protos.size());
            s_ToolState.selectedGrassProto = static_cast<int>(asset.AddGrassPrototype(proto));
            scene.SetDirty(true);
        }
    }

    if (protos.empty())
    {
        ImGui::TextDisabled("No grass prototypes added yet.");
        return;
    }

    for (int i = 0; i < static_cast<int>(protos.size()); ++i)
    {
        ImGui::PushID(i);
        bool selected = (s_ToolState.selectedGrassProto == i);
        std::string label = std::to_string(i) + ": " + protos[i].name;
        if (ImGui::Selectable(label.c_str(), selected))
            s_ToolState.selectedGrassProto = i;
        ImGui::PopID();
    }

    s_ToolState.selectedGrassProto = std::clamp(s_ToolState.selectedGrassProto, 0, static_cast<int>(protos.size()) - 1);
    TerrainGrassPrototype& proto = asset.GetGrassPrototypeMutable(s_ToolState.selectedGrassProto);

    ImGui::Spacing();
    float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
    if (ImGui::Button("Fill Prototype", ImVec2(halfW, 22.0f)))
    {
        const uint32_t res = asset.GetGrassResolution();
        if (res > 0)
        {
            TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
            auto before = asset.GetGrassDensityMap(s_ToolState.selectedGrassProto);
            auto& dst = asset.GetGrassDensityMapMutable(s_ToolState.selectedGrassProto);
            uint8_t fillVal = static_cast<uint8_t>(std::clamp(std::round(s_ToolState.grassTargetDensity * 255.0f), 0.0f, 255.0f));
            std::fill(dst.begin(), dst.end(), fillVal);
            asset.MarkGrassDirty();

            CommandHistory::Get().Execute(std::make_unique<TerrainGrassStrokeCommand>(
                asset.GetUUID(), static_cast<size_t>(s_ToolState.selectedGrassProto), fullRect,
                std::move(before), dst, "Fill Grass Prototype"));
            scene.SetDirty(true);
        }
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button("Remove Prototype", ImVec2(halfW, 22.0f)))
    {
        asset.RemoveGrassPrototype(static_cast<size_t>(s_ToolState.selectedGrassProto));
        s_ToolState.selectedGrassProto = std::max(0, s_ToolState.selectedGrassProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    ImGui::Spacing();
    ImGui::PushID(s_ToolState.selectedGrassProto + 500);
    bool changed = false;
    if (UI::BeginPropertyTable("GrassProtoProps"))
    {
        UI::PropertyLabel("Name");
        char nameBuf[64]{};
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", proto.name.c_str());
        if (ImGui::InputText("##GrassName", nameBuf, sizeof(nameBuf)))
        {
            proto.name = nameBuf;
            changed = true;
        }

        UI::PropertyLabel("Custom Clump Mesh");
        changed |= DrawAssetDropField("GrassMesh", proto.meshUUID, "Built-in Crossed Blades", IsMeshAssetPath);

        UI::PropertyLabel("Albedo Texture");
        changed |= DrawAssetDropField("GrassTex", proto.albedoTextureUUID, "Drop Grass Albedo Texture", IsTextureAssetPath);

        UI::PropertyLabel("Custom Material / Shader");
        changed |= DrawAssetDropField("GrassMat", proto.materialUUID, "Built-in Grass Shader", IsMaterialAssetPath);

        if (proto.albedoTextureUUID.IsValid())
        {
            UI::PropertyLabel("Color Tint Strength");
            changed |= ImGui::SliderFloat("##GrassAlbedoTint", &proto.albedoTintStrength, 0.0f, 1.0f, "%.2f");
        }

        UI::PropertyLabel("Base Color");
        changed |= ImGui::ColorEdit4("##BaseCol", &proto.baseColor.x);

        UI::PropertyLabel("Tip Color");
        changed |= ImGui::ColorEdit4("##TipCol", &proto.tipColor.x);

        UI::PropertyLabel("Dry / Variation Color");
        changed |= ImGui::ColorEdit4("##DryCol", &proto.dryColor.x);

        UI::PropertyLabel("Width Range (m)");
        changed |= ImGui::DragFloatRange2("##WidthRange", &proto.minWidth, &proto.maxWidth, 0.02f, 0.05f, 10.0f, "%.2f", "%.2f");

        UI::PropertyLabel("Height Range (m)");
        changed |= ImGui::DragFloatRange2("##HeightRange", &proto.minHeight, &proto.maxHeight, 0.02f, 0.05f, 10.0f, "%.2f", "%.2f");

        UI::PropertyLabel("Position Jitter");
        changed |= ImGui::SliderFloat("##GrassJitter", &proto.positionJitter, 0.0f, 1.5f, "%.2f");

        UI::PropertyLabel("Rotation Randomness");
        changed |= ImGui::SliderFloat("##GrassRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Tilt Randomness");
        changed |= ImGui::SliderFloat("##GrassTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Color Randomness");
        changed |= ImGui::SliderFloat("##GrassColRand", &proto.colorRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Translucency");
        changed |= ImGui::SliderFloat("##GrassTranslucency", &proto.translucency, 0.0f, 1.5f, "%.2f");

        UI::PropertyLabel("Density (per m2)");
        changed |= ImGui::SliderFloat("##GrassDensityMult", &proto.densityMultiplier, 0.1f, 12.0f, "%.2f");

        UI::PropertyLabel("Max Distance");
        changed |= ImGui::SliderFloat("##GrassMaxDist", &proto.maxDistance, 10.0f, 400.0f, "%.0f m");

        UI::PropertyLabel("Fade Range");
        changed |= ImGui::SliderFloat("##GrassFade", &proto.fadeRange, 1.0f, 100.0f, "%.1f m");

        UI::PropertyLabel("Wind Strength");
        changed |= ImGui::SliderFloat("##GrassWindStr", &proto.windStrength, 0.0f, 2.5f, "%.2f");

        UI::PropertyLabel("Wind Speed");
        changed |= ImGui::SliderFloat("##GrassWindSpd", &proto.windSpeed, 0.0f, 8.0f, "%.2f");

        UI::PropertyLabel("Alpha Cutoff");
        changed |= ImGui::SliderFloat("##GrassCutoff", &proto.alphaCutoff, 0.01f, 0.95f, "%.2f");

        UI::PropertyLabel("Slope Range (deg)");
        changed |= ImGui::DragFloatRange2("##GrassSlope", &proto.minSlopeDeg, &proto.maxSlopeDeg, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

        UI::PropertyLabel("Align To Normal");
        changed |= ImGui::Checkbox("##GrassAlign", &proto.alignToNormal);

        UI::PropertyLabel("Cast Shadows");
        changed |= ImGui::Checkbox("##GrassShadow", &proto.castShadows);

        UI::EndPropertyTable();
    }
    ImGui::PopID();

    if (changed)
    {
        asset.RebuildDependencies();
        asset.MarkGrassDirty();
        scene.SetDirty(true);
    }

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Auto Populate Grass"))
    {
        const float maxTerrainH = std::max(1.0f, asset.GetMaxHeight());
        s_ToolState.autoGrassMaxHeight = std::min(s_ToolState.autoGrassMaxHeight, maxTerrainH);
        s_ToolState.autoGrassMinHeight = std::clamp(s_ToolState.autoGrassMinHeight, 0.0f, maxTerrainH);

        if (UI::BeginPropertyTable("AutoGrassTable"))
        {
            UI::PropertyLabel("Height Range (m)");
            ImGui::DragFloatRange2("##AutoGrassH", &s_ToolState.autoGrassMinHeight, &s_ToolState.autoGrassMaxHeight, 0.25f, 0.0f, maxTerrainH, "%.1f", "%.1f");

            UI::PropertyLabel("Slope Range (deg)");
            ImGui::DragFloatRange2("##AutoGrassSlope", &s_ToolState.autoGrassMinSlope, &s_ToolState.autoGrassMaxSlope, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

            UI::PropertyLabel("Filter By Layer");
            DrawLayerFilterCombo("##AutoGrassLayer", asset, s_ToolState.autoGrassLayerFilter);

            if (s_ToolState.autoGrassLayerFilter >= 0)
            {
                UI::PropertyLabel("Min Layer Weight");
                ImGui::SliderFloat("##AutoGrassLayerW", &s_ToolState.autoGrassMinLayerWeight, 0.0f, 1.0f, "%.2f");
            }

            UI::PropertyLabel("Density");
            ImGui::SliderFloat("##AutoGrassDensity", &s_ToolState.autoGrassDensity, 0.05f, 1.0f, "%.2f");

            UI::PropertyLabel("Patch Noise");
            ImGui::SliderFloat("##AutoGrassNoise", &s_ToolState.autoGrassNoiseStrength, 0.0f, 1.0f, "%.2f");

            UI::PropertyLabel("Clear Existing");
            ImGui::Checkbox("##AutoGrassClear", &s_ToolState.autoGrassClearExisting);

            UI::EndPropertyTable();
        }

        if (ImGui::Button("Generate Grass", ImVec2(-FLT_MIN, 24.0f)))
            AutoPopulateGrass(scene, asset, static_cast<size_t>(s_ToolState.selectedGrassProto));
    }
}

void DrawTreesTab(Scene& scene, TerrainAsset& asset)
{
    ImGui::Spacing();
    if (UI::BeginPropertyTable("TreeBrushTable"))
    {
        UI::PropertyLabel("Brush Radius");
        ImGui::SliderFloat("##TreeBrushRadius", &s_ToolState.brushRadius, 0.5f, 150.0f, "%.1f m");

        UI::PropertyLabel("Instances");
        ImGui::SliderInt("##TreeBrushCount", &s_ToolState.treeBrushDensity, 1, 25);

        UI::PropertyLabel("Min Spacing");
        ImGui::SliderFloat("##TreeSpacing", &s_ToolState.treeMinSpacing, 0.2f, 30.0f, "%.1f m");
        UI::EndPropertyTable();
    }
    ImGui::TextDisabled("Hold Shift + Drag to erase prop instances inside brush.");

    ImGui::Spacing();
    ImGui::Separator();

    auto& protos = asset.GetTreePrototypesMutable();
    if (ImGui::Button("+ Add Prop Prototype", ImVec2(-FLT_MIN, 24.0f)))
    {
        if (protos.size() < MAX_TERRAIN_TREE_PROTOTYPES)
        {
            TerrainTreePrototype proto;
            proto.name = "Prop " + std::to_string(protos.size());
            s_ToolState.selectedTreeProto = static_cast<int>(asset.AddTreePrototype(proto));
            scene.SetDirty(true);
        }
    }

    ImGui::TextDisabled("Total Placed Props: %zu", asset.GetTreeInstances().size());

    if (protos.empty())
    {
        ImGui::TextDisabled("No prop prototypes added yet.");
        return;
    }

    for (int i = 0; i < static_cast<int>(protos.size()); ++i)
    {
        ImGui::PushID(i);
        bool selected = (s_ToolState.selectedTreeProto == i);
        std::string label = std::to_string(i) + ": " + protos[i].name;
        if (ImGui::Selectable(label.c_str(), selected))
            s_ToolState.selectedTreeProto = i;
        ImGui::PopID();
    }

    s_ToolState.selectedTreeProto = std::clamp(s_ToolState.selectedTreeProto, 0, static_cast<int>(protos.size()) - 1);
    TerrainTreePrototype& proto = protos[s_ToolState.selectedTreeProto];

    ImGui::Spacing();
    float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
    if (ImGui::Button("Clear Prototype Instances", ImVec2(halfW, 22.0f)))
    {
        auto before = asset.GetTreeInstances();
        auto& instances = asset.GetTreeInstancesMutable();
        const uint32_t targetIdx = static_cast<uint32_t>(s_ToolState.selectedTreeProto);
        instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const TerrainTreeInstance& inst) {
            return inst.prototypeIndex == targetIdx;
        }), instances.end());
        if (instances.size() != before.size())
        {
            asset.MarkTreesDirty();
            CommandHistory::Get().Execute(std::make_unique<TerrainTreeStrokeCommand>(
                asset.GetUUID(), std::move(before), instances, "Clear Prop Prototype Instances"));
            scene.SetDirty(true);
        }
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button("Remove Prototype", ImVec2(halfW, 22.0f)))
    {
        asset.RemoveTreePrototype(static_cast<size_t>(s_ToolState.selectedTreeProto));
        s_ToolState.selectedTreeProto = std::max(0, s_ToolState.selectedTreeProto - 1);
        asset.RebuildDependencies();
        scene.SetDirty(true);
        return;
    }

    if (ImGui::Button("Rerandomize Placed Props", ImVec2(-FLT_MIN, 22.0f)))
    {
        auto before = asset.GetTreeInstances();
        auto& instances = asset.GetTreeInstancesMutable();
        const uint32_t targetIdx = static_cast<uint32_t>(s_ToolState.selectedTreeProto);
        std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);
        const float rotRand = std::clamp(proto.rotationRandomness, 0.0f, 1.0f);
        const float minS = std::min(proto.minScale, proto.maxScale);
        const float maxS = std::max(proto.minScale, proto.maxScale);
        const float midS = 0.5f * (minS + maxS);
        const float scaleRand = std::clamp(proto.scaleRandomness, 0.0f, 1.0f);

        bool anyUpdated = false;
        for (auto& inst : instances)
        {
            if (inst.prototypeIndex != targetIdx)
                continue;
            inst.rotationY = (rotRand > 0.001f) ? (unitDist(s_BrushRng) * 6.28318530718f * rotRand) : 0.0f;
            const float sampledS = glm::mix(minS, maxS, unitDist(s_BrushRng));
            inst.scale = glm::mix(midS, sampledS, scaleRand);
            anyUpdated = true;
        }
        if (anyUpdated)
        {
            asset.MarkTreesDirty();
            CommandHistory::Get().Execute(std::make_unique<TerrainTreeStrokeCommand>(
                asset.GetUUID(), std::move(before), instances, "Re-randomize Placed Props"));
            scene.SetDirty(true);
        }
    }

    ImGui::Spacing();
    ImGui::PushID(s_ToolState.selectedTreeProto + 900);
    bool changed = false;
    if (UI::BeginPropertyTable("TreeProtoProps"))
    {
        UI::PropertyLabel("Name");
        char nameBuf[64]{};
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", proto.name.c_str());
        if (ImGui::InputText("##TreeName", nameBuf, sizeof(nameBuf)))
        {
            proto.name = nameBuf;
            changed = true;
        }

        UI::PropertyLabel("Prefab (.rprefab)");
        changed |= DrawAssetDropFieldCustom("TreePrefab", proto.prefabUUID, "Drop Prefab or Model", ResolvePrefabDropUUID);

        UI::PropertyLabel("Single Mesh");
        changed |= DrawAssetDropField("TreeMesh", proto.meshUUID, proto.prefabUUID.IsValid() ? "Using Prefab" : "Drop Mesh Asset", IsMeshAssetPath);

        UI::PropertyLabel("Material Override");
        changed |= DrawAssetDropField("TreeMat", proto.materialUUID, proto.prefabUUID.IsValid() ? "Prefab Materials" : "Mesh Default Material", IsMaterialAssetPath);

        UI::PropertyLabel("Scale Range");
        changed |= ImGui::DragFloatRange2("##TreeScale", &proto.minScale, &proto.maxScale, 0.02f, 0.05f, 20.0f, "%.2f", "%.2f");

        UI::PropertyLabel("Scale Randomness");
        changed |= ImGui::SliderFloat("##PropScaleRand", &proto.scaleRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Rotation Randomness");
        if (ImGui::SliderFloat("##PropRotRand", &proto.rotationRandomness, 0.0f, 1.0f, "%.2f"))
        {
            proto.randomYaw = (proto.rotationRandomness > 0.001f);
            changed = true;
        }

        UI::PropertyLabel("Tilt Randomness");
        changed |= ImGui::SliderFloat("##PropTiltRand", &proto.tiltRandomness, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Max Cull Distance");
        changed |= ImGui::SliderFloat("##TreeDist", &proto.maxDistance, 20.0f, 2500.0f, "%.0f m");

        UI::PropertyLabel("Align To Slope");
        changed |= ImGui::Checkbox("##TreeAlign", &proto.alignToNormal);

        UI::PropertyLabel("Cast Shadows");
        changed |= ImGui::Checkbox("##TreeShadow", &proto.castShadows);

        static const char* kColliderModes[] = { "None", "Capsule", "Prefab Colliders" };
        int colModeIdx = std::clamp(static_cast<int>(proto.colliderMode), 0, 2);
        UI::PropertyLabel("Collider Mode");
        if (ImGui::Combo("##TreeColMode", &colModeIdx, kColliderModes, IM_ARRAYSIZE(kColliderModes)))
        {
            proto.colliderMode = static_cast<TerrainTreeColliderMode>(colModeIdx);
            proto.hasCollider = (proto.colliderMode != TerrainTreeColliderMode::None);
            changed = true;
        }

        if (proto.colliderMode == TerrainTreeColliderMode::Capsule)
        {
            UI::PropertyLabel("Collider Radius");
            changed |= ImGui::DragFloat("##TreeColRad", &proto.colliderRadius, 0.02f, 0.05f, 20.0f, "%.2f m");

            UI::PropertyLabel("Collider Half Height");
            changed |= ImGui::DragFloat("##TreeColHH", &proto.colliderHalfHeight, 0.05f, 0.05f, 50.0f, "%.2f m");

            UI::PropertyLabel("Collider Offset");
            changed |= ImGui::DragFloat3("##TreeColOff", &proto.colliderOffset.x, 0.05f, -50.0f, 50.0f, "%.2f");
        }
        else if (proto.colliderMode == TerrainTreeColliderMode::PrefabColliders && !proto.prefabUUID.IsValid())
        {
            UI::PropertyLabel("Prefab Status");
            ImGui::TextDisabled("Assign a .rprefab above to use its colliders.");
        }

        UI::PropertyLabel("NavMesh Obstacle");
        changed |= ImGui::Checkbox("##TreeNav", &proto.affectNavMesh);

        UI::EndPropertyTable();
    }
    ImGui::PopID();

    if (changed)
    {
        asset.RebuildDependencies();
        asset.MarkTreesDirty();
        scene.SetDirty(true);
    }

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Auto Populate Props"))
    {
        const float maxTerrainH = std::max(1.0f, asset.GetMaxHeight());
        s_ToolState.autoPropMaxHeight = std::min(s_ToolState.autoPropMaxHeight, maxTerrainH);
        s_ToolState.autoPropMinHeight = std::clamp(s_ToolState.autoPropMinHeight, 0.0f, maxTerrainH);

        if (UI::BeginPropertyTable("AutoPropTable"))
        {
            UI::PropertyLabel("Target Count");
            ImGui::DragInt("##AutoPropCount", &s_ToolState.autoPropCount, 10.0f, 1, 50000);

            UI::PropertyLabel("Min Spacing (m)");
            ImGui::SliderFloat("##AutoPropSpacing", &s_ToolState.autoPropMinSpacing, 0.25f, 50.0f, "%.1f m");

            UI::PropertyLabel("Height Range (m)");
            ImGui::DragFloatRange2("##AutoPropH", &s_ToolState.autoPropMinHeight, &s_ToolState.autoPropMaxHeight, 0.25f, 0.0f, maxTerrainH, "%.1f", "%.1f");

            UI::PropertyLabel("Slope Range (deg)");
            ImGui::DragFloatRange2("##AutoPropSlope", &s_ToolState.autoPropMinSlope, &s_ToolState.autoPropMaxSlope, 0.5f, 0.0f, 90.0f, "%.0f", "%.0f");

            UI::PropertyLabel("Filter By Layer");
            DrawLayerFilterCombo("##AutoPropLayer", asset, s_ToolState.autoPropLayerFilter);

            if (s_ToolState.autoPropLayerFilter >= 0)
            {
                UI::PropertyLabel("Min Layer Weight");
                ImGui::SliderFloat("##AutoPropLayerW", &s_ToolState.autoPropMinLayerWeight, 0.0f, 1.0f, "%.2f");
            }

            UI::PropertyLabel("Seed");
            ImGui::DragInt("##AutoPropSeed", &s_ToolState.autoPropSeed, 1.0f, 0, 999999);

            UI::PropertyLabel("Clear Existing");
            ImGui::Checkbox("##AutoPropClear", &s_ToolState.autoPropClearExisting);

            UI::EndPropertyTable();
        }

        if (ImGui::Button("Generate Props", ImVec2(-FLT_MIN, 24.0f)))
            AutoPopulateProps(scene, asset, static_cast<uint32_t>(s_ToolState.selectedTreeProto));
    }
}

void DrawSettingsTab(Scene& scene, TerrainComponent& comp, const Ref<TerrainAsset>& assetPtr)
{
    TerrainAsset& asset = *assetPtr;
    ImGui::Spacing();
    ImGui::TextDisabled("Dimensions & Grid Resolution");

    if (UI::BeginPropertyTable("TerrainDimsTable"))
    {
        float dims[3] = { asset.GetWorldWidth(), asset.GetWorldLength(), asset.GetMaxHeight() };
        UI::PropertyLabel("World Width (X)");
        bool dimChanged = ImGui::DragFloat("##WorldW", &dims[0], 1.0f, 4.0f, 16384.0f, "%.1f m");

        UI::PropertyLabel("World Length (Z)");
        dimChanged |= ImGui::DragFloat("##WorldL", &dims[1], 1.0f, 4.0f, 16384.0f, "%.1f m");

        UI::PropertyLabel("Max Height (Y)");
        dimChanged |= ImGui::DragFloat("##MaxH", &dims[2], 0.5f, 1.0f, 4096.0f, "%.1f m");

        if (dimChanged)
        {
            asset.SetDimensions(dims[0], dims[1], dims[2]);
            scene.SetDirty(true);
        }

        const uint32_t heightChoices[] = { 65, 129, 257, 513, 1025, 2049, 4097 };
        const char* heightLabels[] = { "65 x 65", "129 x 129", "257 x 257", "513 x 513", "1025 x 1025", "2049 x 2049", "4097 x 4097" };
        int curHeightIdx = 3;
        for (int i = 0; i < 7; ++i)
        {
            if (asset.GetHeightResolution() == heightChoices[i])
                curHeightIdx = i;
        }
        UI::PropertyLabel("Heightmap Resolution");
        if (ImGui::Combo("##HeightResCombo", &curHeightIdx, heightLabels, 7))
        {
            asset.ResizeHeightmap(heightChoices[curHeightIdx]);
            scene.SetDirty(true);
        }

        const uint32_t mapChoices[] = { 64, 128, 256, 512, 1024, 2048 };
        const char* mapLabels[] = { "64 x 64", "128 x 128", "256 x 256", "512 x 512", "1024 x 1024", "2048 x 2048" };
        int curSplatIdx = 3;
        int curGrassIdx = 3;
        for (int i = 0; i < 6; ++i)
        {
            if (asset.GetSplatResolution() == mapChoices[i])
                curSplatIdx = i;
            if (asset.GetGrassResolution() == mapChoices[i])
                curGrassIdx = i;
        }

        UI::PropertyLabel("Splatmap Resolution");
        if (ImGui::Combo("##SplatResCombo", &curSplatIdx, mapLabels, 6))
        {
            asset.ResizeSplatmaps(mapChoices[curSplatIdx]);
            scene.SetDirty(true);
        }

        UI::PropertyLabel("Grass Map Resolution");
        if (ImGui::Combo("##GrassResCombo", &curGrassIdx, mapLabels, 6))
        {
            asset.ResizeGrassMaps(mapChoices[curGrassIdx]);
            scene.SetDirty(true);
        }

        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("Rendering & Wind");

    if (UI::BeginPropertyTable("TerrainRenderProps"))
    {
        UI::PropertyLabel("LOD Distance Scale");
        ImGui::SliderFloat("##LODDistScale", &comp.lodDistanceMultiplier, 0.25f, 4.0f, "%.2f");

        UI::PropertyLabel("Max CDLOD Levels");
        ImGui::SliderInt("##MaxLODLevels", &comp.maxLODLevels, 1, 8);

        if (DrawLayerTextureFilterCombo(asset))
            scene.SetDirty(true);

        UI::PropertyLabel("Macro Anti-Tiling");
        ImGui::SliderFloat("##AntiTile", &comp.antiTilingStrength, 0.0f, 1.0f, "%.2f");

        UI::PropertyLabel("Triplanar Slope Start");
        ImGui::SliderFloat("##TriSlope", &comp.triplanarSlopeThreshold, 0.05f, 0.95f, "%.2f");

        UI::PropertyLabel("Cast Shadows");
        ImGui::Checkbox("##TerrainCastShad", &comp.castShadows);

        UI::PropertyLabel("Receive Shadows");
        ImGui::Checkbox("##TerrainRecvShad", &comp.receiveShadows);

        UI::PropertyLabel("Draw Grass");
        ImGui::Checkbox("##TerrainDrawGrass", &comp.drawGrass);

        UI::PropertyLabel("Draw Props");
        ImGui::Checkbox("##TerrainDrawTrees", &comp.drawTrees);

        const char* shadowCascadeOptions[] = { "Disabled", "Cascade 0", "Cascade 0 - 1", "Cascade 0 - 2", "Cascade 0 - 3" };
        if (comp.castShadows && comp.drawTrees)
        {
            UI::PropertyLabel("Prop Shadow Cascade");
            int propIdx = std::clamp(comp.propShadowMaxCascade + 1, 0, MaxShadowCascades);
            if (ImGui::Combo("##TerrainPropShadowCascade", &propIdx, shadowCascadeOptions, MaxShadowCascades + 1))
                comp.propShadowMaxCascade = propIdx - 1;
        }

        if (comp.castShadows && comp.drawGrass)
        {
            UI::PropertyLabel("Foliage Shadow Cascade");
            int foliageIdx = std::clamp(comp.foliageShadowMaxCascade + 1, 0, MaxShadowCascades);
            if (ImGui::Combo("##TerrainFoliageShadowCascade", &foliageIdx, shadowCascadeOptions, MaxShadowCascades + 1))
                comp.foliageShadowMaxCascade = foliageIdx - 1;
        }

        UI::PropertyLabel("Wind Direction");
        ImGui::SliderFloat("##WindDir", &comp.windDirectionDeg, 0.0f, 360.0f, "%.0f deg");

        UI::PropertyLabel("Wind Multiplier");
        ImGui::SliderFloat("##WindMult", &comp.globalWindMultiplier, 0.0f, 4.0f, "%.2f");

        UI::EndPropertyTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("Heightmap Import / Export");

    static bool s_FlipHeightmapY = false;
    ImGui::Checkbox("Flip Vertically on Import", &s_FlipHeightmapY);

    ImGui::Button("Drop Heightmap Texture", ImVec2(-FLT_MIN, 28.0f));
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr(static_cast<const char*>(payload->Data));
            std::filesystem::path droppedPath(pathStr);
            std::string ext = droppedPath.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".bmp" || ext == ".r16" || ext == ".raw")
            {
                const uint32_t res = asset.GetHeightResolution();
                TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
                auto beforeH = asset.GetHeights();
                if (TerrainSerializer::ImportHeightmap(assetPtr, droppedPath, s_FlipHeightmapY))
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainHeightStrokeCommand>(
                        asset.GetUUID(), fullRect, std::move(beforeH), asset.GetHeights(),
                        TerrainDirtyRect{}, std::vector<uint8_t>{}, std::vector<uint8_t>{},
                        "Import Heightmap"));
                    scene.SetDirty(true);
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    std::filesystem::path startDir = ProjectManager::IsProjectLoaded()
        ? ProjectManager::GetAssetDirectory()
        : std::filesystem::current_path();

    if (ImGui::Button("Import Heightmap...", ImVec2(-FLT_MIN, 24.0f)))
    {
        AssetUUID uuid = asset.GetUUID();
        bool flipY = s_FlipHeightmapY;
        EditorFileDialog::Open(
            "Import Heightmap",
            FileDialogMode::OpenFile,
            { ".png", ".r16", ".raw", ".jpg", ".tga" },
            startDir,
            [uuid, flipY](const std::filesystem::path& chosen) {
                auto targetAsset = AssetManager::Get().GetAsset<TerrainAsset>(uuid);
                if (!targetAsset)
                    return;

                const uint32_t res = targetAsset->GetHeightResolution();
                TerrainDirtyRect fullRect{ 0, 0, res - 1, res - 1, true };
                auto beforeH = targetAsset->GetHeights();
                if (TerrainSerializer::ImportHeightmap(targetAsset, chosen, flipY))
                {
                    CommandHistory::Get().Execute(std::make_unique<TerrainHeightStrokeCommand>(
                        uuid, fullRect, std::move(beforeH), targetAsset->GetHeights(),
                        TerrainDirtyRect{}, std::vector<uint8_t>{}, std::vector<uint8_t>{},
                        "Import Heightmap"));
                }
            }
        );
    }

    float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
    if (ImGui::Button("Export 16-bit PNG...", ImVec2(halfW, 24.0f)))
    {
        AssetUUID uuid = asset.GetUUID();
        EditorFileDialog::Open(
            "Export Heightmap (16-bit PNG)",
            FileDialogMode::SaveFile,
            { ".png" },
            startDir,
            [uuid](const std::filesystem::path& chosen) {
                auto targetAsset = AssetManager::Get().GetAsset<TerrainAsset>(uuid);
                if (targetAsset)
                    TerrainSerializer::ExportHeightmapPNG16(targetAsset, chosen);
            },
            "heightmap_16bit.png"
        );
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button("Export 16-bit RAW...", ImVec2(halfW, 24.0f)))
    {
        AssetUUID uuid = asset.GetUUID();
        EditorFileDialog::Open(
            "Export Heightmap (16-bit RAW)",
            FileDialogMode::SaveFile,
            { ".r16", ".raw" },
            startDir,
            [uuid](const std::filesystem::path& chosen) {
                auto targetAsset = AssetManager::Get().GetAsset<TerrainAsset>(uuid);
                if (targetAsset)
                    TerrainSerializer::ExportHeightmapRAW16(targetAsset, chosen);
            },
            "heightmap.r16"
        );
    }
}

void DrawCollisionFilterUI(Physics::CollisionFilter& filter, bool& outChanged)
{
    auto DrawBitGrid = [&](const char* headerTitle, uint32_t& bitField)
    {
        ImGui::TextDisabled("%s", headerTitle);
        float btnSize = (ImGui::GetContentRegionAvail().x - (7.0f * 4.0f)) / 8.0f;
        btnSize = std::max(btnSize, 18.0f);

        auto activeProj = ProjectManager::GetActiveProject();
        for (int i = 0; i < 32; ++i)
        {
            bool active = (bitField & (1u << i)) != 0;
            if (active)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62f, 0.56f, 0.80f, 0.85f));
            else
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.17f, 0.17f, 0.23f, 0.60f));

            ImGui::PushID(i);
            if (ImGui::Button(std::to_string(i + 1).c_str(), ImVec2(btnSize, btnSize)))
            {
                if (active) bitField &= ~(1u << i);
                else bitField |= (1u << i);
                outChanged = true;
            }
            if (ImGui::IsItemHovered())
            {
                std::string layerName;
                if (activeProj)
                    layerName = activeProj->GetSettings().GetPhysicsLayerNameByBit(i);
                if (!layerName.empty())
                    ImGui::SetTooltip("Layer %d: %s", i + 1, layerName.c_str());
                else
                    ImGui::SetTooltip("Layer %d", i + 1);
            }
            ImGui::PopID();
            ImGui::PopStyleColor();

            if ((i % 8) != 7)
                ImGui::SameLine(0.0f, 4.0f);
        }
    };

    ImGui::PushID("TerrainColFilter");
    DrawBitGrid("Collision Layer", filter.layer);
    ImGui::Spacing();
    DrawBitGrid("Collision Mask", filter.mask);
    ImGui::PopID();
}

} // namespace

TerrainEditorToolState& TerrainInspectors::GetToolState()
{
    return s_ToolState;
}

bool TerrainInspectors::IsBrushModeActive(Scene& scene, entt::entity selectedEntity)
{
    if (scene.GetState() != SceneState::EDIT || selectedEntity == entt::null)
        return false;

    const auto& reg = scene.GetRegistry();
    if (!reg.valid(selectedEntity) || !reg.any_of<TerrainComponent>(selectedEntity))
        return false;

    const auto& tc = reg.get<TerrainComponent>(selectedEntity);
    if (!tc.terrainAssetUUID.IsValid())
        return false;

    return s_ToolState.activeTab == TerrainToolTab::Sculpt ||
           s_ToolState.activeTab == TerrainToolTab::Paint ||
           s_ToolState.activeTab == TerrainToolTab::Grass ||
           s_ToolState.activeTab == TerrainToolTab::Trees;
}

Entity TerrainInspectors::CreateTerrainEntityWithNewAsset(Scene& scene, const glm::vec3& position)
{
    auto& assetReg = AssetManager::Get().GetRegistry();
    std::filesystem::path terrainDir = ProjectManager::IsProjectLoaded()
        ? (ProjectManager::GetAssetDirectory() / "Terrains")
        : (assetReg.GetAssetDir().empty() ? std::filesystem::current_path() : (assetReg.GetAssetDir() / "Terrains"));

    std::filesystem::path assetPath = MakeUniqueTerrainPath(terrainDir, "NewTerrain");
    Ref<TerrainAsset> asset = TerrainSerializer::CreateNew(assetPath, assetReg);
    if (asset)
    {
        assetReg.RegisterPath(asset->GetUUID(), assetPath);
        if (!assetReg.GetAssetDir().empty())
            assetReg.Scan(assetReg.GetAssetDir());
        EditorUtils::ClearAssetFileNameCache();
    }

    Entity entity = scene.CreateEntity("Terrain");
    entity.GetComponent<TransformComponent>().SetPosition(position);
    auto& terrainComp = entity.AddComponent<TerrainComponent>();
    if (asset)
        terrainComp.SetTerrainAsset(asset->GetUUID());
    entity.AddComponent<TerrainColliderComponent>();
    return entity;
}

bool TerrainInspectors::SaveDirtyTerrainAssets(Scene& scene)
{
    bool allOk = true;
    std::unordered_set<AssetUUID> visited;
    auto view = scene.GetRegistry().view<TerrainComponent>();
    for (auto e : view)
    {
        const auto& tc = view.get<TerrainComponent>(e);
        if (!tc.terrainAssetUUID.IsValid() || !visited.insert(tc.terrainAssetUUID).second)
            continue;

        auto asset = tc.GetTerrainAsset();
        if (asset && asset->IsAssetDirty())
        {
            if (!SaveSingleTerrainAsset(asset))
                allOk = false;
        }
    }
    return allOk;
}

void TerrainInspectors::Draw(Scene& scene, entt::entity selectedEntity)
{
    entt::registry& registry = scene.GetRegistry();

    UI::DrawComponent<TerrainComponent>("Terrain", registry, selectedEntity, [&](TerrainComponent& comp)
    {
        std::string currentTerrainLabel = FormatAssetSlotName(comp.terrainAssetUUID, "");
        UI::DrawFullWidthAssetDropSlot("Drop Terrain Asset (.rterrain)", currentTerrainLabel, [&](const std::string& pathStr) {
            std::string lower = pathStr;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.ends_with(".rterrain"))
            {
                AssetUUID uuid = ResolveAssetUUIDFromPath(pathStr);
                if (uuid.IsValid())
                    comp.SetTerrainAsset(uuid);
            }
        });

        Ref<TerrainAsset> asset = comp.GetTerrainAsset();

        float halfW = (ImGui::GetContentRegionAvail().x - 4.0f) * 0.5f;
        if (ImGui::Button("New Terrain Asset", ImVec2(asset ? halfW : -FLT_MIN, 24.0f)))
        {
            auto& assetReg = AssetManager::Get().GetRegistry();
            std::filesystem::path terrainDir = ProjectManager::IsProjectLoaded()
                ? (ProjectManager::GetAssetDirectory() / "Terrains")
                : (assetReg.GetAssetDir().empty() ? std::filesystem::current_path() : (assetReg.GetAssetDir() / "Terrains"));
            std::filesystem::path newPath = MakeUniqueTerrainPath(terrainDir, "Terrain");
            Ref<TerrainAsset> created = TerrainSerializer::CreateNew(newPath, assetReg);
            if (created)
            {
                assetReg.RegisterPath(created->GetUUID(), newPath);
                if (!assetReg.GetAssetDir().empty())
                    assetReg.Scan(assetReg.GetAssetDir());
                EditorUtils::ClearAssetFileNameCache();
                comp.SetTerrainAsset(created->GetUUID());
                asset = comp.GetTerrainAsset();
                scene.SetDirty(true);
            }
        }

        if (asset)
        {
            ImGui::SameLine(0.0f, 4.0f);
            bool dirty = asset->IsAssetDirty();
            if (dirty)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.55f, 0.30f, 0.90f));

            const char* saveLabel = dirty ? "Save Terrain *" : "Save Terrain";
            if (ImGui::Button(saveLabel, ImVec2(halfW, 24.0f)))
                SaveSingleTerrainAsset(asset);

            if (dirty)
                ImGui::PopStyleColor();
        }

        if (!asset || !asset->IsValid())
        {
            ImGui::Spacing();
            ImGui::TextDisabled("Assign or create a .rterrain asset to start sculpting.");
            return;
        }

        ImGui::Spacing();

        struct ModeBtnDef { const char* label; TerrainToolTab tab; };
        const ModeBtnDef modes[] = {
            { "Transform", TerrainToolTab::None },
            { "Sculpt",    TerrainToolTab::Sculpt },
            { "Paint",     TerrainToolTab::Paint },
            { "Grass",     TerrainToolTab::Grass },
            { "Props",     TerrainToolTab::Trees },
            { "Settings",  TerrainToolTab::Settings }
        };

        float totalW = ImGui::GetContentRegionAvail().x;
        float modeBtnW = std::max(46.0f, (totalW - 15.0f) / 6.0f);
        for (int i = 0; i < 6; ++i)
        {
            bool active = (s_ToolState.activeTab == modes[i].tab);
            if (active)
            {
                ImVec4 acc = GetAccentColor();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(acc.x, acc.y, acc.z, 0.80f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(acc.x, acc.y, acc.z, 0.95f));
            }
            if (ImGui::Button(modes[i].label, ImVec2(modeBtnW, 26.0f)))
                s_ToolState.activeTab = modes[i].tab;
            if (active)
                ImGui::PopStyleColor(2);
            if (i < 5)
                ImGui::SameLine(0.0f, 3.0f);
        }

        ImGui::Separator();

        switch (s_ToolState.activeTab)
        {
        case TerrainToolTab::None:
            ImGui::Spacing();
            ImGui::TextDisabled("Select Sculpt, Paint, Grass, or Props above to brush in the Viewport.");
            break;
        case TerrainToolTab::Sculpt:
            DrawSculptTab(*asset);
            break;
        case TerrainToolTab::Paint:
            DrawPaintTab(scene, *asset);
            break;
        case TerrainToolTab::Grass:
            DrawGrassTab(scene, *asset);
            break;
        case TerrainToolTab::Trees:
            DrawTreesTab(scene, *asset);
            break;
        case TerrainToolTab::Settings:
            DrawSettingsTab(scene, comp, asset);
            break;
        }
    });

    UI::DrawComponent<TerrainColliderComponent>("Terrain Collider", registry, selectedEntity, [](TerrainColliderComponent& col)
    {
        bool changed = false;
        if (UI::BeginPropertyTable("TerrainColliderTable"))
        {
            UI::PropertyLabel("Friction");
            changed |= ImGui::SliderFloat("##TCFriction", &col.friction, 0.0f, 1.5f, "%.2f");

            UI::PropertyLabel("Restitution");
            changed |= ImGui::SliderFloat("##TCRestitution", &col.restitution, 0.0f, 1.0f, "%.2f");

            UI::PropertyLabel("Prop Colliders");
            changed |= ImGui::Checkbox("##TCTrees", &col.includeTreeColliders);

            UI::EndPropertyTable();
        }

        if (ImGui::CollapsingHeader("Collision Filter"))
            DrawCollisionFilterUI(col.collisionFilter, changed);

        if (changed)
            col.SetDirty();
    });
}

void TerrainInspectors::HandleViewportBrush(Engine* engine,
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
        ClearPreview();
        return;
    }

    Scene& scene = engine->GetActiveScene();
    entt::entity selected = EditorSelection::Get().GetPrimary();
    if (!IsBrushModeActive(scene, selected))
    {
        if (s_ActiveStroke.active)
            CommitBrushStroke(scene);
        ClearPreview();
        return;
    }

    auto& reg = scene.GetRegistry();
    auto& tc = reg.get<TerrainComponent>(selected);
    auto& tr = reg.get<TransformComponent>(selected);
    Ref<TerrainAsset> asset = tc.GetTerrainAsset();
    EditorCamera* cam = dynamic_cast<EditorCamera*>(engine->GetCameraOverride());
    if (!asset || !asset->IsValid() || !cam || displaySize.x <= 1.0f || displaySize.y <= 1.0f)
    {
        if (s_ActiveStroke.active)
            CommitBrushStroke(scene);
        ClearPreview();
        return;
    }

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

    if (!inViewport || isBlockedByUI || ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
        ImGui::IsPopupOpen(static_cast<const char*>(nullptr), ImGuiPopupFlags_AnyPopupId))
    {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && s_ActiveStroke.active)
            CommitBrushStroke(scene);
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
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && s_ActiveStroke.active)
            CommitBrushStroke(scene);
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
    preview.targetEntity = selected;
    preview.worldPos = hitWorld;
    preview.radius = s_ToolState.brushRadius;
    preview.falloff = s_ToolState.brushFalloff;
    if (shiftDown)
        preview.color = glm::vec4(1.0f, 0.35f, 0.25f, 0.90f);
    else if (s_ToolState.activeTab == TerrainToolTab::Paint)
        preview.color = glm::vec4(0.25f, 0.90f, 0.55f, 0.88f);
    else if (s_ToolState.activeTab == TerrainToolTab::Grass || s_ToolState.activeTab == TerrainToolTab::Trees)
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
        BeginBrushStroke(*asset, selected);

    if (s_ActiveStroke.active && ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 1.0f / 240.0f, 0.05f);
        const float stepThreshold = std::max(0.05f, localBrushRadius * s_ToolState.brushSpacing);
        bool shouldApply = !s_ActiveStroke.hasLastHit;
        if (s_ActiveStroke.hasLastHit)
        {
            float moved = glm::length(glm::vec2(hitLocal.x - s_ActiveStroke.lastHitLocal.x,
                                                hitLocal.z - s_ActiveStroke.lastHitLocal.z));
            if (s_ToolState.activeTab == TerrainToolTab::Trees)
                shouldApply = (moved >= stepThreshold);
            else
                shouldApply = true;
        }

        if (shouldApply)
        {
            switch (s_ToolState.activeTab)
            {
            case TerrainToolTab::Sculpt:
                ApplySculptDab(*asset, hitLocal, localBrushRadius, dt, shiftDown);
                break;
            case TerrainToolTab::Paint:
                ApplyPaintDab(*asset, hitLocal, localBrushRadius, dt, shiftDown);
                break;
            case TerrainToolTab::Grass:
                ApplyGrassDab(*asset, hitLocal, localBrushRadius, dt, shiftDown);
                break;
            case TerrainToolTab::Trees:
                ApplyTreeDab(*asset, hitLocal, localBrushRadius, shiftDown);
                break;
            default:
                break;
            }
            s_ActiveStroke.lastHitLocal = hitLocal;
            s_ActiveStroke.hasLastHit = true;
        }
    }

    if (s_ActiveStroke.active && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        CommitBrushStroke(scene);
}

} // namespace rv
