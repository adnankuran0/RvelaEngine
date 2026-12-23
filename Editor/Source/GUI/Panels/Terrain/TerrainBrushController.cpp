#include "editorpch.h"
#include "TerrainBrushController.h"
#include "GUI/Panels/Inspector/InspectorUIUtils.h"
#include "ImGui/imgui.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Core/ProjectManager.h"
#include "EditorUtils.h"
#include "GUI/Style.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "AssetImporters/TerrainSerializer.h"
#include "Renderer/TerrainCache.h"
#include "Renderer/Renderer.h"
#include "Renderer/GPUResourceManager.h"
#include "Asset/Types/TextureAsset.h"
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

struct BrushPreviewMask : BrushAlphaMask
{
    uint32_t previewTex = 0;
};

void UploadBrushPreviewTexture(BrushPreviewMask& mask)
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

struct CustomBrushMaskCache
{
    BrushPreviewMask mask;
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
        ImGui::DragFloat("##BrushRadius", &TerrainBrush::GetToolState().brushRadius, 0.25f, 0.5f, 150.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Strength");
        ImGui::DragFloat("##BrushStrength", &TerrainBrush::GetToolState().brushStrength, 0.01f, 0.02f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

        UI::PropertyLabel("Falloff");
        ImGui::DragFloat("##BrushFalloff", &TerrainBrush::GetToolState().brushFalloff, 0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        UI::EndPropertyTable();
    }
}

void TerrainBrushController::DrawTexturePreview(const AssetUUID& uuid)
{
    if (!uuid.IsValid()) return;
    auto texture = AssetManager::Get().GetAsset<TextureAsset>(uuid);
    if (!texture) return;
    const auto id = Renderer::GetResourceManager().GetOrUploadTexture(texture).GetID();
    if (id)
        ImGui::Image(static_cast<ImTextureID>(id), ImVec2(96, 96), ImVec2(0, 1), ImVec2(1, 0));
}

void TerrainBrushController::DrawBrushMask()
{
    if (ImGui::CollapsingHeader("Brush Mask") && UI::BeginPropertyTable("TerrainBrushMask"))
    {
        s_CustomBrushMask.EnsureLoaded(TerrainBrush::GetToolState().customBrushMaskUUID);
        UI::PropertyLabel("Alpha Mask");
        if (DrawAssetDropField("CustomBrushMask", TerrainBrush::GetToolState().customBrushMaskUUID, "Circle (Drop Mask)", IsTextureAssetPath))
            s_CustomBrushMask.EnsureLoaded(TerrainBrush::GetToolState().customBrushMaskUUID);

        if (s_CustomBrushMask.HasMask())
        {
            if (s_CustomBrushMask.mask.previewTex != 0)
            {
                UI::PropertyLabel("Mask Preview");
                ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(s_CustomBrushMask.mask.previewTex)), ImVec2(48.0f, 48.0f));
            }

            UI::PropertyLabel("Mask Rotation");
            ImGui::DragFloat("##BrushRot", &TerrainBrush::GetToolState().brushRotationDeg, 1.0f, 0.0f, 360.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);

            UI::PropertyLabel("Random Rotation");
            ImGui::Checkbox("##BrushRandRot", &TerrainBrush::GetToolState().brushRandomRotation);
        }

        UI::EndPropertyTable();
    }
}

bool TerrainBrushController::IsBrushModeActive(const Scene& scene, entt::entity terrain)
{
    if (scene.GetState() != SceneState::EDIT || terrain == entt::null || TerrainBrush::GetToolState().activeTab == TerrainToolTab::None)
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
        TerrainBrush::GetActiveStroke().Reset();
        ClearPreview();
        return;
    }

    Scene& scene = engine->GetActiveScene();
    if (!IsBrushModeActive(scene, terrain))
    {
        if (TerrainBrush::GetActiveStroke().active)
            TerrainBrush::CommitBrushStroke(scene);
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
        if (TerrainBrush::GetActiveStroke().active)
            TerrainBrush::CommitBrushStroke(scene);
        ClearPreview();
        return;
    }

    if (TerrainBrush::GetActiveStroke().active && (TerrainBrush::GetActiveStroke().scene != &scene || TerrainBrush::GetActiveStroke().entity != terrain ||
        TerrainBrush::GetActiveStroke().terrainUUID != asset->GetUUID() || TerrainBrush::GetActiveStroke().mode != TerrainBrush::GetToolState().activeTab ||
        TerrainBrush::GetActiveStroke().sculptTool != TerrainBrush::GetToolState().sculptTool || !ImGui::IsMouseDown(ImGuiMouseButton_Left)))
        TerrainBrush::CommitBrushStroke(scene);

    if ((ImGui::IsWindowFocused() || ImGui::IsWindowHovered()) && !ImGui::GetIO().WantTextInput)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket))
            TerrainBrush::GetToolState().brushRadius = std::max(0.5f, TerrainBrush::GetToolState().brushRadius * 0.85f);
        if (ImGui::IsKeyPressed(ImGuiKey_RightBracket))
            TerrainBrush::GetToolState().brushRadius = std::min(250.0f, TerrainBrush::GetToolState().brushRadius * 1.18f);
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
    const bool ignoreHoles = (TerrainBrush::GetToolState().activeTab == TerrainToolTab::Sculpt && TerrainBrush::GetToolState().sculptTool == TerrainSculptTool::Hole);
    if (!asset->RaycastLocal(rayOriginLocal, rayDirLocal, 15000.0f, hitTLocal, hitLocal, ignoreHoles))
    {
        ClearPreview();
        return;
    }

    const glm::vec3 hitWorld = glm::vec3(worldMat * glm::vec4(hitLocal, 1.0f));
    const glm::vec3 worldScale = glm::max(glm::abs(tr.GetWorldScale()), glm::vec3(1e-3f));
    const float avgScaleXZ = 0.5f * (worldScale.x + worldScale.z);
    const float localBrushRadius = TerrainBrush::GetToolState().brushRadius / avgScaleXZ;

    const bool shiftDown = ImGui::GetIO().KeyShift;
    const bool ctrlDown = ImGui::GetIO().KeyCtrl;

    TerrainBrushPreview preview;
    preview.active = true;
    preview.targetEntity = terrain;
    preview.worldPos = hitWorld;
    preview.radius = (TerrainBrush::GetToolState().activeTab == TerrainToolTab::Props && TerrainBrush::GetToolState().singleProp && !shiftDown)
        ? 0.2f : TerrainBrush::GetToolState().brushRadius;
    preview.falloff = TerrainBrush::GetToolState().brushFalloff;
    if (shiftDown)
        preview.color = glm::vec4(1.0f, 0.35f, 0.25f, 0.90f);
    else if (TerrainBrush::GetToolState().activeTab == TerrainToolTab::Paint)
        preview.color = glm::vec4(0.25f, 0.90f, 0.55f, 0.88f);
    else if (TerrainBrush::GetToolState().activeTab == TerrainToolTab::Folliage || TerrainBrush::GetToolState().activeTab == TerrainToolTab::Props)
        preview.color = glm::vec4(0.45f, 0.95f, 0.25f, 0.88f);
    else
        preview.color = glm::vec4(0.18f, 0.75f, 1.0f, 0.90f);
    TerrainCache::Get().SetBrushPreview(preview);

    if (ctrlDown && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        if (TerrainBrush::GetToolState().activeTab == TerrainToolTab::Sculpt)
        {
            if (TerrainBrush::GetToolState().sculptTool == TerrainSculptTool::Flatten)
            {
                TerrainBrush::GetToolState().flattenTargetNormHeight = std::clamp(
                    hitLocal.y / std::max(asset->GetMaxHeight(), 1e-3f), 0.0f, 1.0f);
                return;
            }
            if (TerrainBrush::GetToolState().sculptTool == TerrainSculptTool::Ramp)
            {
                TerrainBrush::GetToolState().rampStartLocal = hitLocal;
                TerrainBrush::GetToolState().rampHasStart = true;
                return;
            }
        }
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ctrlDown)
        TerrainBrush::BeginBrushStroke(scene, *asset, terrain);

    if (TerrainBrush::GetActiveStroke().active && ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 1.0f / 240.0f, 0.05f);
        const BrushAlphaMask* mask = nullptr;
        if (TerrainBrush::GetToolState().activeTab != TerrainToolTab::Props)
        {
            s_CustomBrushMask.EnsureLoaded(TerrainBrush::GetToolState().customBrushMaskUUID);
            if (s_CustomBrushMask.HasMask()) mask = &s_CustomBrushMask.mask;
        }
        TerrainBrush::Apply(*asset, hitLocal, localBrushRadius, dt, shiftDown, mask);
    }
}
}
