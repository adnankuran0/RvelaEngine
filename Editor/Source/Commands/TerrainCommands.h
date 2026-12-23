#pragma once
#include "Command.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TerrainAsset.h"
#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>

namespace rv {

class TerrainHeightStrokeCommand : public Command
{
public:
    TerrainHeightStrokeCommand(AssetUUID terrainUUID,
                               TerrainDirtyRect heightRect,
                               std::vector<float> beforeHeights,
                               std::vector<float> afterHeights,
                               TerrainDirtyRect holeRect = {},
                               std::vector<uint8_t> beforeHoles = {},
                               std::vector<uint8_t> afterHoles = {},
                               std::string name = "Sculpt Terrain")
        : m_TerrainUUID(terrainUUID)
        , m_HeightRect(heightRect)
        , m_BeforeHeights(std::move(beforeHeights))
        , m_AfterHeights(std::move(afterHeights))
        , m_HoleRect(holeRect)
        , m_BeforeHoles(std::move(beforeHoles))
        , m_AfterHoles(std::move(afterHoles))
        , m_Name(std::move(name))
    {}

    static std::vector<float> CaptureHeightSubRect(const TerrainAsset& asset, const TerrainDirtyRect& rect)
    {
        if (!rect.valid || !asset.IsValid())
            return {};

        const uint32_t res = asset.GetHeightResolution();
        const uint32_t minX = std::min(rect.minX, res - 1);
        const uint32_t minZ = std::min(rect.minZ, res - 1);
        const uint32_t maxX = std::min(rect.maxX, res - 1);
        const uint32_t maxZ = std::min(rect.maxZ, res - 1);
        if (minX > maxX || minZ > maxZ)
            return {};

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        std::vector<float> out(static_cast<size_t>(w) * h);
        const auto& src = asset.GetHeights();

        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t srcRow = static_cast<size_t>(minZ + z) * res + minX;
            const size_t dstRow = static_cast<size_t>(z) * w;
            std::copy_n(src.data() + srcRow, w, out.data() + dstRow);
        }
        return out;
    }

    static void ApplyHeightSubRect(TerrainAsset& asset, const TerrainDirtyRect& rect, const std::vector<float>& values)
    {
        if (!rect.valid || !asset.IsValid() || values.empty())
            return;

        const uint32_t res = asset.GetHeightResolution();
        const uint32_t minX = std::min(rect.minX, res - 1);
        const uint32_t minZ = std::min(rect.minZ, res - 1);
        const uint32_t maxX = std::min(rect.maxX, res - 1);
        const uint32_t maxZ = std::min(rect.maxZ, res - 1);
        if (minX > maxX || minZ > maxZ)
            return;

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        if (values.size() != static_cast<size_t>(w) * h)
            return;

        auto& dst = asset.GetHeightsMutable();
        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t dstRow = static_cast<size_t>(minZ + z) * res + minX;
            const size_t srcRow = static_cast<size_t>(z) * w;
            std::copy_n(values.data() + srcRow, w, dst.data() + dstRow);
        }
        asset.MarkHeightsDirty(minX, minZ, maxX, maxZ);
    }

    static std::vector<uint8_t> CaptureHoleSubRect(const TerrainAsset& asset, const TerrainDirtyRect& rect)
    {
        const uint32_t quads = asset.GetQuadCountPerSide();
        if (!rect.valid || quads == 0)
            return {};

        const uint32_t minX = std::min(rect.minX, quads - 1);
        const uint32_t minZ = std::min(rect.minZ, quads - 1);
        const uint32_t maxX = std::min(rect.maxX, quads - 1);
        const uint32_t maxZ = std::min(rect.maxZ, quads - 1);
        if (minX > maxX || minZ > maxZ)
            return {};

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        std::vector<uint8_t> out(static_cast<size_t>(w) * h);
        const auto& src = asset.GetHoleMask();

        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t srcRow = static_cast<size_t>(minZ + z) * quads + minX;
            const size_t dstRow = static_cast<size_t>(z) * w;
            std::copy_n(src.data() + srcRow, w, out.data() + dstRow);
        }
        return out;
    }

    static void ApplyHoleSubRect(TerrainAsset& asset, const TerrainDirtyRect& rect, const std::vector<uint8_t>& values)
    {
        const uint32_t quads = asset.GetQuadCountPerSide();
        if (!rect.valid || quads == 0 || values.empty())
            return;

        const uint32_t minX = std::min(rect.minX, quads - 1);
        const uint32_t minZ = std::min(rect.minZ, quads - 1);
        const uint32_t maxX = std::min(rect.maxX, quads - 1);
        const uint32_t maxZ = std::min(rect.maxZ, quads - 1);
        if (minX > maxX || minZ > maxZ)
            return;

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        if (values.size() != static_cast<size_t>(w) * h)
            return;

        auto& dst = asset.GetHoleMaskMutable();
        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t dstRow = static_cast<size_t>(minZ + z) * quads + minX;
            const size_t srcRow = static_cast<size_t>(z) * w;
            std::copy_n(values.data() + srcRow, w, dst.data() + dstRow);
        }
        asset.MarkHolesDirty(minX, minZ, maxX, maxZ);
    }

    void Execute() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;

        if (m_HeightRect.valid && !m_AfterHeights.empty())
            ApplyHeightSubRect(*asset, m_HeightRect, m_AfterHeights);
        if (m_HoleRect.valid && !m_AfterHoles.empty())
            ApplyHoleSubRect(*asset, m_HoleRect, m_AfterHoles);
    }

    void Undo() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;

        if (m_HeightRect.valid && !m_BeforeHeights.empty())
            ApplyHeightSubRect(*asset, m_HeightRect, m_BeforeHeights);
        if (m_HoleRect.valid && !m_BeforeHoles.empty())
            ApplyHoleSubRect(*asset, m_HoleRect, m_BeforeHoles);
    }

    std::string GetName() const override { return m_Name; }

private:
    AssetUUID m_TerrainUUID;
    TerrainDirtyRect m_HeightRect;
    std::vector<float> m_BeforeHeights;
    std::vector<float> m_AfterHeights;
    TerrainDirtyRect m_HoleRect;
    std::vector<uint8_t> m_BeforeHoles;
    std::vector<uint8_t> m_AfterHoles;
    std::string m_Name;
};

class TerrainSplatStrokeCommand : public Command
{
public:
    TerrainSplatStrokeCommand(AssetUUID terrainUUID,
                              TerrainDirtyRect rect,
                              std::vector<uint8_t> beforeSplat0,
                              std::vector<uint8_t> beforeSplat1,
                              std::vector<uint8_t> afterSplat0,
                              std::vector<uint8_t> afterSplat1,
                              std::string name = "Paint Terrain")
        : m_TerrainUUID(terrainUUID)
        , m_Rect(rect)
        , m_BeforeSplat0(std::move(beforeSplat0))
        , m_BeforeSplat1(std::move(beforeSplat1))
        , m_AfterSplat0(std::move(afterSplat0))
        , m_AfterSplat1(std::move(afterSplat1))
        , m_Name(std::move(name))
    {}

    static std::vector<uint8_t> CaptureSplatSubRect(const TerrainAsset& asset, size_t mapIndex, const TerrainDirtyRect& rect)
    {
        const uint32_t res = asset.GetSplatResolution();
        if (!rect.valid || res == 0)
            return {};

        const uint32_t minX = std::min(rect.minX, res - 1);
        const uint32_t minZ = std::min(rect.minZ, res - 1);
        const uint32_t maxX = std::min(rect.maxX, res - 1);
        const uint32_t maxZ = std::min(rect.maxZ, res - 1);
        if (minX > maxX || minZ > maxZ)
            return {};

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        std::vector<uint8_t> out(static_cast<size_t>(w) * h * 4);
        const auto& src = asset.GetSplatMap(mapIndex);

        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t srcOffset = (static_cast<size_t>(minZ + z) * res + minX) * 4;
            const size_t dstOffset = static_cast<size_t>(z) * w * 4;
            std::copy_n(src.data() + srcOffset, static_cast<size_t>(w) * 4, out.data() + dstOffset);
        }
        return out;
    }

    static void ApplySplatSubRect(TerrainAsset& asset,
                                  const TerrainDirtyRect& rect,
                                  const std::vector<uint8_t>& splat0,
                                  const std::vector<uint8_t>& splat1)
    {
        const uint32_t res = asset.GetSplatResolution();
        if (!rect.valid || res == 0)
            return;

        const uint32_t minX = std::min(rect.minX, res - 1);
        const uint32_t minZ = std::min(rect.minZ, res - 1);
        const uint32_t maxX = std::min(rect.maxX, res - 1);
        const uint32_t maxZ = std::min(rect.maxZ, res - 1);
        if (minX > maxX || minZ > maxZ)
            return;

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        const size_t expectedBytes = static_cast<size_t>(w) * h * 4;
        if (splat0.size() != expectedBytes || splat1.size() != expectedBytes)
            return;

        auto& dst0 = asset.GetSplatMapMutable(0);
        auto& dst1 = asset.GetSplatMapMutable(1);
        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t dstOffset = (static_cast<size_t>(minZ + z) * res + minX) * 4;
            const size_t srcOffset = static_cast<size_t>(z) * w * 4;
            std::copy_n(splat0.data() + srcOffset, static_cast<size_t>(w) * 4, dst0.data() + dstOffset);
            std::copy_n(splat1.data() + srcOffset, static_cast<size_t>(w) * 4, dst1.data() + dstOffset);
        }
        asset.MarkSplatsDirty(minX, minZ, maxX, maxZ);
    }

    void Execute() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;
        ApplySplatSubRect(*asset, m_Rect, m_AfterSplat0, m_AfterSplat1);
    }

    void Undo() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;
        ApplySplatSubRect(*asset, m_Rect, m_BeforeSplat0, m_BeforeSplat1);
    }

    std::string GetName() const override { return m_Name; }

private:
    AssetUUID m_TerrainUUID;
    TerrainDirtyRect m_Rect;
    std::vector<uint8_t> m_BeforeSplat0;
    std::vector<uint8_t> m_BeforeSplat1;
    std::vector<uint8_t> m_AfterSplat0;
    std::vector<uint8_t> m_AfterSplat1;
    std::string m_Name;
};

class TerrainFolliageStrokeCommand : public Command
{
public:
    TerrainFolliageStrokeCommand(AssetUUID terrainUUID,
                              size_t prototypeIndex,
                              TerrainDirtyRect rect,
                              std::vector<uint8_t> beforeDensity,
                              std::vector<uint8_t> afterDensity,
                              std::string name = "Paint Terrain Folliage")
        : m_TerrainUUID(terrainUUID)
        , m_PrototypeIndex(prototypeIndex)
        , m_Rect(rect)
        , m_BeforeDensity(std::move(beforeDensity))
        , m_AfterDensity(std::move(afterDensity))
        , m_Name(std::move(name))
    {}

    static std::vector<uint8_t> CaptureFolliageSubRect(const TerrainAsset& asset, size_t protoIndex, const TerrainDirtyRect& rect)
    {
        const uint32_t res = asset.GetGrassResolution();
        if (!rect.valid || res == 0 || protoIndex >= asset.GetGrassPrototypes().size())
            return {};

        const uint32_t minX = std::min(rect.minX, res - 1);
        const uint32_t minZ = std::min(rect.minZ, res - 1);
        const uint32_t maxX = std::min(rect.maxX, res - 1);
        const uint32_t maxZ = std::min(rect.maxZ, res - 1);
        if (minX > maxX || minZ > maxZ)
            return {};

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        std::vector<uint8_t> out(static_cast<size_t>(w) * h);
        const auto& src = asset.GetGrassDensityMap(protoIndex);

        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t srcOffset = static_cast<size_t>(minZ + z) * res + minX;
            const size_t dstOffset = static_cast<size_t>(z) * w;
            std::copy_n(src.data() + srcOffset, w, out.data() + dstOffset);
        }
        return out;
    }

    static void ApplyFolliageSubRect(TerrainAsset& asset, size_t protoIndex, const TerrainDirtyRect& rect, const std::vector<uint8_t>& values)
    {
        const uint32_t res = asset.GetGrassResolution();
        if (!rect.valid || res == 0 || protoIndex >= asset.GetGrassPrototypes().size())
            return;

        const uint32_t minX = std::min(rect.minX, res - 1);
        const uint32_t minZ = std::min(rect.minZ, res - 1);
        const uint32_t maxX = std::min(rect.maxX, res - 1);
        const uint32_t maxZ = std::min(rect.maxZ, res - 1);
        if (minX > maxX || minZ > maxZ)
            return;

        const uint32_t w = maxX - minX + 1;
        const uint32_t h = maxZ - minZ + 1;
        if (values.size() != static_cast<size_t>(w) * h)
            return;

        auto& dst = asset.GetGrassDensityMapMutable(protoIndex);
        for (uint32_t z = 0; z < h; ++z)
        {
            const size_t dstOffset = static_cast<size_t>(minZ + z) * res + minX;
            const size_t srcOffset = static_cast<size_t>(z) * w;
            std::copy_n(values.data() + srcOffset, w, dst.data() + dstOffset);
        }
        asset.MarkGrassDirty();
    }

    void Execute() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;
        ApplyFolliageSubRect(*asset, m_PrototypeIndex, m_Rect, m_AfterDensity);
    }

    void Undo() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;
        ApplyFolliageSubRect(*asset, m_PrototypeIndex, m_Rect, m_BeforeDensity);
    }

    std::string GetName() const override { return m_Name; }

    bool MergeWith(Command& next) override
    {
        auto* stroke = dynamic_cast<TerrainFolliageStrokeCommand*>(&next);
        if (!stroke || stroke->m_TerrainUUID != m_TerrainUUID || stroke->m_PrototypeIndex != m_PrototypeIndex ||
            stroke->m_Rect.minX != m_Rect.minX || stroke->m_Rect.minZ != m_Rect.minZ ||
            stroke->m_Rect.maxX != m_Rect.maxX || stroke->m_Rect.maxZ != m_Rect.maxZ)
            return false;

        m_AfterDensity = std::move(stroke->m_AfterDensity);
        return true;
    }

private:
    AssetUUID m_TerrainUUID;
    size_t m_PrototypeIndex = 0;
    TerrainDirtyRect m_Rect;
    std::vector<uint8_t> m_BeforeDensity;
    std::vector<uint8_t> m_AfterDensity;
    std::string m_Name;
};

struct TerrainPropEdit
{
    size_t index;
    TerrainTreeInstance instance;
    bool added;
};

class TerrainPropBrushCommand final : public Command
{
public:
    TerrainPropBrushCommand(AssetUUID uuid, std::vector<TerrainPropEdit> edits)
        : m_UUID(uuid), m_Edits(std::move(edits)) {}

    void Execute() override
    {
        if (auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_UUID))
            for (const auto& edit : m_Edits)
                Apply(*asset, edit, edit.added);
    }

    void Undo() override
    {
        if (auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_UUID))
            for (auto it = m_Edits.rbegin(); it != m_Edits.rend(); ++it)
                Apply(*asset, *it, !it->added);
    }

    std::string GetName() const override { return "Paint Terrain Props"; }

private:
    static void Apply(TerrainAsset& asset, const TerrainPropEdit& edit, bool add)
    {
        if (add) asset.InsertTree(edit.index, edit.instance);
        else asset.EraseTree(edit.index);
    }
    AssetUUID m_UUID;
    std::vector<TerrainPropEdit> m_Edits;
};

class TerrainPropStrokeCommand : public Command
{
public:
    TerrainPropStrokeCommand(AssetUUID terrainUUID,
                             std::vector<TerrainTreeInstance> beforeInstances,
                             std::vector<TerrainTreeInstance> afterInstances,
                             std::string name = "Paint Terrain Props")
        : m_TerrainUUID(terrainUUID)
        , m_BeforeInstances(std::move(beforeInstances))
        , m_AfterInstances(std::move(afterInstances))
        , m_Name(std::move(name))
    {}

    void Execute() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;
        asset->GetTreeInstancesMutable() = m_AfterInstances;
        asset->MarkTreesDirty();
    }

    void Undo() override
    {
        auto asset = AssetManager::Get().GetAsset<TerrainAsset>(m_TerrainUUID);
        if (!asset)
            return;
        asset->GetTreeInstancesMutable() = m_BeforeInstances;
        asset->MarkTreesDirty();
    }

    std::string GetName() const override { return m_Name; }

    bool MergeWith(Command& next) override
    {
        auto* stroke = dynamic_cast<TerrainPropStrokeCommand*>(&next);
        if (!stroke || stroke->m_TerrainUUID != m_TerrainUUID)
            return false;

        m_AfterInstances = std::move(stroke->m_AfterInstances);
        return true;
    }

private:
    AssetUUID m_TerrainUUID;
    std::vector<TerrainTreeInstance> m_BeforeInstances;
    std::vector<TerrainTreeInstance> m_AfterInstances;
    std::string m_Name;
};

} // namespace rv
