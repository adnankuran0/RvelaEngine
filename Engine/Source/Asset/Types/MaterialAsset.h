#pragma once
#include "Asset/Asset.h"
#include "Asset/AssetUUID.h"
#include "Asset/Types/MaterialData.h"
#include "Core/Ref.h"
#include <atomic>

namespace rv {

class TextureAsset;
class ShaderAsset;

class MaterialAsset : public Asset, public MaterialData
{
public:
    explicit MaterialAsset(AssetUUID uuid) : Asset(uuid) {}

    MaterialAsset& operator=(const MaterialAsset& other)
    {
        if (this == &other) return *this;
        InvalidateTextureCache();
        static_cast<MaterialData&>(*this) = static_cast<const MaterialData&>(other);
        BumpVersion();
        return *this;
    }

    MaterialData& GetData() noexcept { return *this; }
    const MaterialData& GetData() const noexcept { return *this; }

    uint64_t GetVersion() const noexcept { return m_Version.load(std::memory_order_acquire); }
    void BumpVersion() noexcept { m_Version.fetch_add(1, std::memory_order_release); }

    bool IsValid() const { return true; }

    void InvalidateTextureCache() const
    {
        m_ResolvedAlbedoTex = nullptr;
        m_ResolvedNormalTex = nullptr;
        m_ResolvedMetallicTex = nullptr;
        m_ResolvedRoughnessTex = nullptr;
        m_ResolvedAOTex = nullptr;
        m_ResolvedHeightTex = nullptr;
        m_ResolvedARMTex = nullptr;
        m_ResolvedEmissiveTex = nullptr;
        m_ResolvedSubsurfScatterTex = nullptr;
        m_ResolvedCustomShader = nullptr;
    }

    Ref<TextureAsset> GetAlbedoTexture() const;
    Ref<TextureAsset> GetNormalTexture() const;
    Ref<TextureAsset> GetMetallicTexture() const;
    Ref<TextureAsset> GetRoughnessTexture() const;
    Ref<TextureAsset> GetAOTexture() const;
    Ref<TextureAsset> GetHeightTexture() const;
    Ref<TextureAsset> GetARMTexture() const;
    Ref<TextureAsset> GetEmissiveTexture() const;
    Ref<TextureAsset> GetSubsurfScatterTexture() const;
    Ref<ShaderAsset> GetCustomShaderAsset() const;

private:
    friend class MaterialLoader;
    std::atomic<uint64_t> m_Version{ 1 };
    mutable Ref<TextureAsset> m_ResolvedAlbedoTex;
    mutable Ref<TextureAsset> m_ResolvedNormalTex;
    mutable Ref<TextureAsset> m_ResolvedMetallicTex;
    mutable Ref<TextureAsset> m_ResolvedRoughnessTex;
    mutable Ref<TextureAsset> m_ResolvedAOTex;
    mutable Ref<TextureAsset> m_ResolvedHeightTex;
    mutable Ref<TextureAsset> m_ResolvedARMTex;
    mutable Ref<TextureAsset> m_ResolvedEmissiveTex;
    mutable Ref<TextureAsset> m_ResolvedSubsurfScatterTex;
    mutable Ref<ShaderAsset> m_ResolvedCustomShader;
};

}
