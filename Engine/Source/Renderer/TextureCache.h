#pragma once
#include "Texture.h"
#include "Core/Ref.h"
#include "Asset/Types/TextureAsset.h"
#include "Asset/AssetUUID.h"

namespace rv {

// Thin compatibility facade forwarding to Renderer::GetResourceManager()
class TextureCache
{
public:
    static TextureCache& Get()
    {
        static TextureCache instance;
        return instance;
    }

    void SetCapacity(size_t capacity);
    Texture& GetOrCreate(const Ref<TextureAsset>& asset);
    Texture& GetFallback();
    Texture& GetWhiteTexture();
    void Remove(const AssetUUID& uuid);
    void Clear();
    size_t GetSize() const;
    size_t GetCapacity() const;

private:
    TextureCache() = default;
};

}
