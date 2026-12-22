#include "editorpch.h"
#include "TerrainSculptTool.h"
#include "TerrainBrushController.h"
#include "InspectorUIUtils.h"
#include "GUI/Style.h"
#include "ImGui/imgui.h"
#include <algorithm>
#include <cmath>

namespace rv {
void TerrainSculptToolUI::ApplyDab(TerrainAsset& asset,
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
    const BrushDabSampler sampler = TerrainBrushController::MakeBrushDabSampler(localRadius);
    const float boundRadius = (sampler.mask != nullptr) ? (localRadius * 1.41421356f) : localRadius;

    if (TerrainBrushController::GetToolState().sculptTool == TerrainSculptTool::Hole)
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
            TerrainBrushController::GetActiveStroke().holeRect.Expand(minX, minZ, maxX, maxZ);
        }
        return;
    }

    if (TerrainBrushController::GetToolState().sculptTool == TerrainSculptTool::Ramp)
    {
        if (!TerrainBrushController::GetToolState().rampHasStart)
            return;

        glm::vec2 startXZ(TerrainBrushController::GetToolState().rampStartLocal.x, TerrainBrushController::GetToolState().rampStartLocal.z);
        glm::vec2 endXZ(centerLocal.x, centerLocal.z);
        glm::vec2 seg = endXZ - startXZ;
        float segLenSq = glm::dot(seg, seg);
        if (segLenSq < 1e-4f)
            return;

        float startNormH = std::clamp(TerrainBrushController::GetToolState().rampStartLocal.y / maxH, 0.0f, 1.0f);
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

        const float blendRate = std::clamp(TerrainBrushController::GetToolState().brushStrength * dt * 8.0f, 0.0f, 1.0f);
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
                float w = TerrainBrushController::ComputeFalloffWeight(dist, localRadius, TerrainBrushController::GetToolState().brushFalloff);
                if (w <= 0.0f)
                    continue;

                float targetH = glm::mix(startNormH, endNormH, projT);
                float curH = asset.GetNormalizedHeightTexel(x, z);
                asset.SetNormalizedHeightTexel(x, z, glm::mix(curH, targetH, w * blendRate));
            }
        }
        asset.MarkHeightsDirty(minX, minZ, maxX, maxZ);
        TerrainBrushController::GetActiveStroke().heightRect.Expand(minX, minZ, maxX, maxZ);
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
    if (TerrainBrushController::GetToolState().sculptTool == TerrainSculptTool::Smooth)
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

            switch (TerrainBrushController::GetToolState().sculptTool)
            {
            case TerrainSculptTool::RaiseLower:
            {
                float dir = shiftDown ? -1.0f : 1.0f;
                float worldDelta = dir * TerrainBrushController::GetToolState().brushStrength * (localRadius * 0.6f + 4.0f) * dt;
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
                float alpha = std::clamp(w * TerrainBrushController::GetToolState().brushStrength * dt * 10.0f, 0.0f, 1.0f);
                nextH = glm::mix(curH, avg, alpha);
                break;
            }
            case TerrainSculptTool::Flatten:
            {
                float alpha = std::clamp(w * TerrainBrushController::GetToolState().brushStrength * dt * 10.0f, 0.0f, 1.0f);
                nextH = glm::mix(curH, TerrainBrushController::GetToolState().flattenTargetNormHeight, alpha);
                break;
            }
            case TerrainSculptTool::Noise:
            {
                float dir = shiftDown ? -1.0f : 1.0f;
                float n = TerrainBrushController::FBMNoise2D((p.x + worldW * 0.5f) * TerrainBrushController::GetToolState().noiseFrequency,
                                     (p.y + worldL * 0.5f) * TerrainBrushController::GetToolState().noiseFrequency,
                                     TerrainBrushController::GetToolState().noiseSeed);
                float worldDelta = dir * n * TerrainBrushController::GetToolState().brushStrength * (localRadius * 0.5f + 3.0f) * dt;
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
    TerrainBrushController::GetActiveStroke().heightRect.Expand(minX, minZ, maxX, maxZ);
}


void TerrainSculptToolUI::DrawTab(TerrainAsset& asset)
{
    const char* toolLabels[] = { "Raise / Lower", "Smooth", "Flatten", "Ramp", "Noise", "Hole" };
    const float available = ImGui::GetContentRegionAvail().x;
    auto& tool = TerrainBrushController::GetToolState().sculptTool;
    if (available < 200.0f)
    {
        int index = static_cast<int>(tool);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::Combo("##SculptTool", &index, toolLabels, IM_ARRAYSIZE(toolLabels)))
            tool = static_cast<TerrainSculptTool>(index);
    }
    else
    {
        const int columns = available >= 290.0f ? 3 : 2;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float buttonWidth = (available - spacing * (columns - 1)) / columns;
        for (int i = 0; i < IM_ARRAYSIZE(toolLabels); ++i)
        {
            if (i % columns != 0)
                ImGui::SameLine();

            const bool selected = static_cast<int>(tool) == i;
            if (selected)
                ImGui::PushStyleColor(ImGuiCol_Button, GetAccentColor());
            if (ImGui::Button(toolLabels[i], ImVec2(buttonWidth, ImGui::GetFrameHeight())))
                tool = static_cast<TerrainSculptTool>(i);
            if (selected)
                ImGui::PopStyleColor();
        }
    }

    ImGui::Spacing();
    TerrainBrushController::DrawCommonBrushSettings();

    if (TerrainBrushController::GetToolState().sculptTool == TerrainSculptTool::Flatten)
    {
        ImGui::Spacing();
        if (UI::BeginPropertyTable("FlattenSettings"))
        {
            float worldTarget = TerrainBrushController::GetToolState().flattenTargetNormHeight * asset.GetMaxHeight();
            UI::PropertyLabel("Target Height");
            if (ImGui::DragFloat("##FlattenWorldH", &worldTarget, 0.25f, 0.0f, asset.GetMaxHeight(), "%.2f m", ImGuiSliderFlags_AlwaysClamp))
            {
                TerrainBrushController::GetToolState().flattenTargetNormHeight = std::clamp(worldTarget / std::max(asset.GetMaxHeight(), 1e-3f), 0.0f, 1.0f);
            }
            UI::EndPropertyTable();
        }
        ImGui::TextWrapped("Ctrl + click the terrain to sample a height.");
    }
    else if (TerrainBrushController::GetToolState().sculptTool == TerrainSculptTool::Ramp)
    {
        ImGui::Spacing();
        if (TerrainBrushController::GetToolState().rampHasStart)
        {
            ImGui::Text("Ramp Start: (%.1f, %.1f, %.1f)",
                TerrainBrushController::GetToolState().rampStartLocal.x, TerrainBrushController::GetToolState().rampStartLocal.y, TerrainBrushController::GetToolState().rampStartLocal.z);
            if (ImGui::SmallButton("Clear Start Point"))
                TerrainBrushController::GetToolState().rampHasStart = false;
        }
        else
        {
            ImGui::TextWrapped("Ctrl + click to set the ramp start, then drag to its end.");
        }
    }
    else if (TerrainBrushController::GetToolState().sculptTool == TerrainSculptTool::Noise)
    {
        ImGui::Spacing();
        if (UI::BeginPropertyTable("NoiseSettings"))
        {
            UI::PropertyLabel("Frequency");
            ImGui::DragFloat("##NoiseFreq", &TerrainBrushController::GetToolState().noiseFrequency, 0.001f, 0.005f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);

            UI::PropertyLabel("Seed");
            ImGui::DragInt("##NoiseSeed", &TerrainBrushController::GetToolState().noiseSeed, 1.0f, 0, 999999);
            UI::EndPropertyTable();
        }
    }
    TerrainBrushController::DrawBrushMask();
}

} // namespace rv


