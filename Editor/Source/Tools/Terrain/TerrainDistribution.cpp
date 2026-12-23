#include "editorpch.h"
#include "TerrainDistribution.h"
#include "Commands/CommandHistory.h"
#include "Commands/TerrainCommands.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <unordered_map>

namespace rv::TerrainDistribution {

float MinPatchDiameter(const TerrainAsset& asset)
{
    return std::max(0.5f, std::max(asset.GetWorldWidth(), asset.GetWorldLength()) / 384.0f);
}

namespace {
constexpr float Tau = 6.28318530718f;

struct Patch
{
    glm::vec2 center;
    glm::vec2 radii;
    glm::vec2 axis;
    float phase;
    float intensity;
};

template<typename Edit>
auto& GetLiveEdits(const Scene& scene, const TerrainAsset& asset)
{
    static const Scene* currentScene = nullptr;
    static std::unordered_map<AssetUUID, std::map<size_t, std::shared_ptr<Edit>>> edits;
    if (currentScene != &scene)
    {
        edits.clear();
        currentScene = &scene;
    }
    return edits[asset.GetUUID()];
}

template<typename Edit>
std::shared_ptr<Edit> GetLiveEdit(const Scene& scene, const TerrainAsset& asset, size_t prototype)
{
    auto& edit = GetLiveEdits<Edit>(scene, asset)[prototype];
    if (!edit)
        edit = std::make_shared<Edit>();
    return edit;
}

template<typename Edit>
void RemoveLiveEdit(const Scene& scene, const TerrainAsset& asset, size_t prototype)
{
    auto& edits = GetLiveEdits<Edit>(scene, asset);
    edits.erase(prototype);
    for (auto it = edits.upper_bound(prototype); it != edits.end();)
    {
        auto entry = edits.extract(it++);
        --entry.key();
        edits.insert(std::move(entry));
    }
}

std::vector<Patch> BuildPatches(const TerrainAsset& asset, const DistributionSettings& settings, std::mt19937& rng)
{
    const glm::vec2 size(asset.GetWorldWidth(), asset.GetWorldLength());
    const float diameter = std::max(settings.diameter, MinPatchDiameter(asset));
    const int columns = std::max(1, static_cast<int>(std::ceil(size.x / diameter)));
    const int rows = std::max(1, static_cast<int>(std::ceil(size.y / diameter)));
    const glm::vec2 stride = size / glm::vec2(columns, rows);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    std::vector<Patch> patches;
    patches.reserve(static_cast<size_t>(columns) * rows);
    for (int z = 0; z < rows; ++z)
    {
        for (int x = 0; x < columns; ++x)
        {
            if (unit(rng) >= settings.patchFrequency)
                continue;

            const float offsetX = glm::mix(0.07f, 0.93f, unit(rng));
            const float offsetZ = glm::mix(0.07f, 0.93f, unit(rng));
            const glm::vec2 center = (glm::vec2(x, z) + glm::vec2(offsetX, offsetZ)) * stride;
            const float radius = diameter * 0.58f * (1.0f + glm::mix(-0.65f, 0.65f, unit(rng)) * settings.sizeVariation);
            const float aspect = glm::mix(0.48f, 0.95f, unit(rng));
            const float angle = Tau * unit(rng);
            patches.push_back({ center, { radius, radius * aspect }, { std::cos(angle), std::sin(angle) },
                Tau * unit(rng), glm::mix(0.62f, 1.0f, unit(rng)) });
        }
    }
    return patches;
}

float PatchDensity(const Patch& patch, const glm::vec2& point, float softness)
{
    const glm::vec2 delta = point - patch.center;
    const glm::vec2 crossAxis(-patch.axis.y, patch.axis.x);
    const glm::vec2 q(glm::dot(delta, patch.axis) / patch.radii.x, glm::dot(delta, crossAxis) / patch.radii.y);
    const float distanceSq = glm::dot(q, q);
    if (distanceSq >= 1.2f)
        return 0.0f;

    const float variation = 0.16f * std::sin(q.x * 7.0f + patch.phase) * std::sin(q.y * 5.0f - patch.phase);
    const float radius = std::sqrt(std::max(0.0f, distanceSq * (1.0f + variation)));
    return patch.intensity * (1.0f - glm::smoothstep(1.0f - softness, 1.0f, radius));
}

float SiteWeight(const TerrainAsset& asset, const DistributionSettings& settings, const glm::vec2& uv)
{
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f || asset.IsHoleAtUV(uv.x, uv.y))
        return 0.0f;

    const float height = asset.SampleNormalizedHeight(uv.x, uv.y) * asset.GetMaxHeight();
    if (height < settings.minHeight || height > settings.maxHeight)
        return 0.0f;

    float weight = 1.0f;
    if (settings.layer >= 0)
    {
        weight = asset.SampleLayerWeightAtUV(uv.x, uv.y, settings.layer);
        if (weight < settings.minLayerWeight)
            return 0.0f;
    }

    const glm::vec2 xz = asset.UVToLocalXZ(uv.x, uv.y);
    const glm::vec3 normal = asset.GetLocalNormalAt(xz.x, xz.y);
    const float slope = glm::degrees(std::acos(std::clamp(normal.y, -1.0f, 1.0f)));
    return slope >= settings.minSlope && slope <= settings.maxSlope ? weight : 0.0f;
}

std::vector<uint8_t> GenerateFolliage(const TerrainAsset& asset, size_t prototype,
                                      DistributionSettings settings, float density, const std::vector<uint8_t>& authored)
{
    const uint32_t side = asset.GetGrassResolution();
    if (side < 2 || authored.size() != static_cast<size_t>(side) * side)
        return {};

    const auto& proto = asset.GetGrassPrototypes()[prototype];
    settings.minSlope = std::max(settings.minSlope, proto.minSlopeDeg);
    settings.maxSlope = std::min(settings.maxSlope, proto.maxSlopeDeg);
    std::mt19937 rng(static_cast<uint32_t>(settings.seed));
    const auto patches = BuildPatches(asset, settings, rng);
    const glm::vec2 sampleStep = glm::vec2(asset.GetWorldWidth(), asset.GetWorldLength()) / static_cast<float>(side - 1);
    const auto toByte = [](float value) { return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
    std::vector<uint8_t> result(authored.size(), toByte(settings.scatter));

    for (const auto& patch : patches)
    {
        const glm::vec2 radius(patch.radii.x * 1.1f);
        const glm::ivec2 low = glm::max(glm::ivec2(glm::floor((patch.center - radius) / sampleStep)), glm::ivec2(0));
        const glm::ivec2 high = glm::min(glm::ivec2(glm::ceil((patch.center + radius) / sampleStep)), glm::ivec2(side - 1));
        for (int z = low.y; z <= high.y; ++z)
        {
            for (int x = low.x; x <= high.x; ++x)
            {
                const auto value = toByte(PatchDensity(patch, glm::vec2(x, z) * sampleStep, settings.edgeSoftness));
                auto& cell = result[static_cast<size_t>(z) * side + x];
                cell = std::max(cell, value);
            }
        }
    }

    for (uint32_t z = 0; z < side; ++z)
    {
        for (uint32_t x = 0; x < side; ++x)
        {
            const size_t index = static_cast<size_t>(z) * side + x;
            const glm::vec2 uv = glm::vec2(x, z) / static_cast<float>(side - 1);
            const float weight = result[index] > 0 ? SiteWeight(asset, settings, uv) : 0.0f;
            const auto value = toByte((result[index] / 255.0f) * density * weight);
            result[index] = settings.replace ? value : std::max(authored[index], value);
        }
    }
    return result;
}

struct PropResult
{
    std::vector<TerrainTreeInstance> instances;
    size_t keptCount = 0;
};

struct FolliageLiveEdit
{
    std::shared_ptr<const std::vector<uint8_t>> authored;
    std::vector<uint8_t> lastApplied;
};

struct PropLiveEdit
{
    std::vector<TerrainTreeInstance> hidden;
    std::vector<TerrainTreeInstance> generated;
};

std::array<uint32_t, 7> PropPlacementKey(const TerrainTreeInstance& prop)
{
    return { std::bit_cast<uint32_t>(prop.normalizedXZ.x), std::bit_cast<uint32_t>(prop.normalizedXZ.y),
        std::bit_cast<uint32_t>(prop.yawSample), std::bit_cast<uint32_t>(prop.scaleSample),
        std::bit_cast<uint32_t>(prop.orientationSample.x), std::bit_cast<uint32_t>(prop.orientationSample.y),
        std::bit_cast<uint32_t>(prop.verticalOffset) };
}

uint64_t CellKey(int x, int z)
{
    return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(z);
}

PropResult GenerateProps(const TerrainAsset& asset, size_t prototype, const DistributionSettings& settings,
                        int targetCount, int propsPerPatch, float minSpacing, std::vector<TerrainTreeInstance> base)
{
    PropResult result;
    result.instances = std::move(base);
    result.keptCount = result.instances.size();

    const glm::vec2 terrainSize(asset.GetWorldWidth(), asset.GetWorldLength());
    const float spacingSq = minSpacing * minSpacing;
    std::unordered_map<uint64_t, std::vector<glm::vec2>> grid;
    const auto gridCell = [&](const glm::vec2& position) { return glm::ivec2(glm::floor(position / minSpacing)); };
    for (const auto& prop : result.instances)
    {
        const glm::vec2 position = prop.normalizedXZ * terrainSize;
        const glm::ivec2 cell = gridCell(position);
        grid[CellKey(cell.x, cell.y)].push_back(position);
    }

    std::mt19937 rng(static_cast<uint32_t>(settings.seed));
    auto patches = BuildPatches(asset, settings, rng);
    const size_t patchBudget = static_cast<size_t>(std::max(1.0f,
        std::ceil(targetCount * (1.0f - settings.scatter) / propsPerPatch)));
    if (patches.size() > patchBudget && settings.scatter < 1.0f)
    {
        std::shuffle(patches.begin(), patches.end(), rng);
        std::vector<Patch> selectedPatches;
        selectedPatches.reserve(patchBudget);
        for (const auto& patch : patches)
        {
            const glm::vec2 along = patch.axis * patch.radii.x * 0.6f;
            const glm::vec2 across = glm::vec2(-patch.axis.y, patch.axis.x) * patch.radii.y * 0.6f;
            const glm::vec2 probes[] = { patch.center, patch.center + along, patch.center - along,
                patch.center + across, patch.center - across };
            if (std::any_of(std::begin(probes), std::end(probes), [&](const glm::vec2& position) {
                return SiteWeight(asset, settings, position / terrainSize) > 0.0f;
            }))
            {
                selectedPatches.push_back(patch);
                if (selectedPatches.size() == patchBudget)
                    break;
            }
        }
        if (!selectedPatches.empty())
            patches = std::move(selectedPatches);
    }
    if (patches.empty() && settings.scatter <= 0.0f)
        return result;

    std::vector<float> weights;
    weights.reserve(patches.size());
    for (const auto& patch : patches)
        weights.push_back(patch.radii.x * patch.radii.y * patch.intensity);
    std::discrete_distribution<size_t> pickPatch(weights.begin(), weights.end());
    std::mt19937 orientationRng(static_cast<uint32_t>(settings.seed) ^ 0x9E3779B9u);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);


    int placed = 0;
    const int maxAttempts = std::min(targetCount * 64, 320000);
    for (int attempt = 0; attempt < maxAttempts && placed < targetCount; ++attempt)
    {
        glm::vec2 position;
        if (unit(rng) < settings.scatter)
        {
            const float x = unit(rng);
            const float z = unit(rng);
            position = glm::vec2(x, z) * terrainSize;
        }
        else
        {
            if (patches.empty())
                continue;
            const Patch& patch = patches[pickPatch(rng)];
            const float radius = 1.1f * std::sqrt(unit(rng));
            const float angle = Tau * unit(rng);
            const glm::vec2 crossAxis(-patch.axis.y, patch.axis.x);
            position = patch.center + radius * (patch.axis * (std::cos(angle) * patch.radii.x) +
                crossAxis * (std::sin(angle) * patch.radii.y));
            if (unit(rng) >= PatchDensity(patch, position, settings.edgeSoftness))
                continue;
        }

        const glm::vec2 uv = position / terrainSize;
        if (unit(rng) >= SiteWeight(asset, settings, uv))
            continue;

        const glm::ivec2 cell = gridCell(position);
        bool tooClose = false;
        for (int z = -1; z <= 1 && !tooClose; ++z)
        {
            for (int x = -1; x <= 1 && !tooClose; ++x)
            {
                const auto found = grid.find(CellKey(cell.x + x, cell.y + z));
                if (found == grid.end())
                    continue;
                tooClose = std::any_of(found->second.begin(), found->second.end(), [&](const glm::vec2& other) {
                    const glm::vec2 delta = position - other;
                    return glm::dot(delta, delta) < spacingSq;
                });
            }
        }
        if (tooClose)
            continue;

        TerrainTreeInstance prop;
        prop.normalizedXZ = uv;
        prop.prototypeIndex = static_cast<uint32_t>(prototype);
        prop.yawSample = unit(rng);
        prop.scaleSample = unit(rng);
        prop.orientationSample = { unit(orientationRng), unit(orientationRng) };
        result.instances.push_back(prop);
        grid[CellKey(cell.x, cell.y)].push_back(position);
        ++placed;
    }
    return result;
}

class LiveDistributionCommand final : public Command
{
public:
    LiveDistributionCommand(std::unique_ptr<Command> stroke, std::function<void()> record,
                            std::function<void()> restore)
        : m_Stroke(std::move(stroke)), m_Record(std::move(record)), m_Restore(std::move(restore))
    {
    }

    void Execute() override
    {
        m_Stroke->Execute();
        m_Record();
    }

    void Undo() override
    {
        m_Stroke->Undo();
        m_Restore();
    }

    std::string GetName() const override { return m_Stroke->GetName(); }

    bool MergeWith(Command& next) override
    {
        auto* edit = dynamic_cast<LiveDistributionCommand*>(&next);
        if (!edit || !m_Stroke->MergeWith(*edit->m_Stroke))
            return false;
        m_Record = std::move(edit->m_Record);
        return true;
    }

private:
    std::unique_ptr<Command> m_Stroke;
    std::function<void()> m_Record;
    std::function<void()> m_Restore;
};

}

void ClampDistributionSettings(const TerrainAsset& asset, DistributionSettings& settings)
{
    settings.diameter = std::max(MinPatchDiameter(asset), settings.diameter);
    const float maxHeight = std::max(1.0f, asset.GetMaxHeight());
    settings.minHeight = std::min(settings.minHeight, maxHeight);
    settings.maxHeight = std::min(settings.maxHeight, maxHeight);
}

void ApplyFolliage(Scene& scene, TerrainAsset& asset, size_t prototype,
                   const DistributionSettings& settings, float density, uint64_t group)
{
    auto edit = GetLiveEdit<FolliageLiveEdit>(scene, asset, prototype);
    const auto& before = asset.GetGrassDensityMap(prototype);
    auto authored = edit->authored;
    if (!authored || authored->size() != before.size() || edit->lastApplied.size() != before.size())
    {
        authored = std::make_shared<std::vector<uint8_t>>(before);
    }
    else if (edit->lastApplied != before)
    {
        auto updated = std::make_shared<std::vector<uint8_t>>(*authored);
        for (size_t i = 0; i < before.size(); ++i)
        {
            if (before[i] != edit->lastApplied[i])
                (*updated)[i] = before[i];
        }
        authored = std::move(updated);
    }

    auto result = GenerateFolliage(asset, prototype, settings, density, *authored);
    if (result.empty())
        return;
    if (result == before)
    {
        edit->authored = authored;
        edit->lastApplied = before;
        return;
    }

    const auto record = [edit, authored, uuid = asset.GetUUID(), prototype]() {
        auto target = AssetManager::Get().GetAsset<TerrainAsset>(uuid);
        if (!target || prototype >= target->GetGrassPrototypes().size())
            return;
        edit->authored = authored;
        edit->lastApplied = target->GetGrassDensityMap(prototype);
    };

    const uint32_t side = asset.GetGrassResolution();
    auto stroke = std::make_unique<TerrainFolliageStrokeCommand>(asset.GetUUID(), prototype,
        TerrainDirtyRect{ 0, 0, side - 1, side - 1, true }, before, std::move(result), "Generate Folliage");
    CommandHistory::Get().Execute(std::make_unique<LiveDistributionCommand>(std::move(stroke), record, record), group);
    scene.SetDirty(true);
}

void ApplyProps(Scene& scene, TerrainAsset& asset, size_t prototype, const DistributionSettings& settings,
                int count, int propsPerPatch, float spacing, uint64_t group)
{
    auto edit = GetLiveEdit<PropLiveEdit>(scene, asset, prototype);
    const auto& before = asset.GetTreeInstances();
    std::map<std::array<uint32_t, 7>, size_t> generated;
    for (const auto& prop : edit->generated)
        ++generated[PropPlacementKey(prop)];

    auto next = std::make_shared<PropLiveEdit>();
    std::vector<TerrainTreeInstance> base;
    base.reserve(before.size());
    for (const auto& prop : before)
    {
        if (prop.prototypeIndex == prototype)
        {
            auto found = generated.find(PropPlacementKey(prop));
            if (found != generated.end() && found->second > 0)
            {
                --found->second;
                continue;
            }
            if (settings.replace)
            {
                next->hidden.push_back(prop);
                continue;
            }
        }
        base.push_back(prop);
    }

    if (settings.replace)
        next->hidden.insert(next->hidden.end(), edit->hidden.begin(), edit->hidden.end());
    else
    {
        for (auto prop : edit->hidden)
        {
            prop.prototypeIndex = static_cast<uint32_t>(prototype);
            base.push_back(prop);
        }
    }

    auto result = GenerateProps(asset, prototype, settings, count, propsPerPatch, spacing, std::move(base));
    next->generated.assign(result.instances.begin() + result.keptCount, result.instances.end());

    const bool unchanged = result.instances.size() == before.size() &&
        std::equal(result.instances.begin(), result.instances.end(), before.begin(), [](const auto& a, const auto& b) {
            return a.prototypeIndex == b.prototypeIndex && PropPlacementKey(a) == PropPlacementKey(b);
        });
    if (unchanged)
    {
        *edit = std::move(*next);
        return;
    }

    auto previous = std::make_shared<PropLiveEdit>(*edit);
    auto stroke = std::make_unique<TerrainPropStrokeCommand>(asset.GetUUID(), before,
        std::move(result.instances), "Generate Props");
    const auto record = [edit, next]() { *edit = *next; };
    const auto restore = [edit, previous]() { *edit = *previous; };
    CommandHistory::Get().Execute(std::make_unique<LiveDistributionCommand>(std::move(stroke), record, restore), group);
    scene.SetDirty(true);
}

void OnFolliagePrototypeRemoved(const Scene& scene, const TerrainAsset& asset, size_t prototype)
{
    RemoveLiveEdit<FolliageLiveEdit>(scene, asset, prototype);
}

void OnPropPrototypeRemoved(const Scene& scene, const TerrainAsset& asset, size_t prototype)
{
    RemoveLiveEdit<PropLiveEdit>(scene, asset, prototype);
}

}
