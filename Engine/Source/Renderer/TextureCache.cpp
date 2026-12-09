#include "rvelapch.h"
#include "TextureCache.h"
#include "Renderer.h"

using namespace rv;

void TextureCache::SetCapacity(size_t capacity)
{
    Renderer::GetResourceManager().SetTextureCapacity(capacity);
}

Texture& TextureCache::GetOrCreate(const Ref<TextureAsset>& asset)
{
    return Renderer::GetResourceManager().GetOrUploadTexture(asset);
}

Texture& TextureCache::GetFallback()
{
    return Renderer::GetResourceManager().GetFallbackTexture();
}

Texture& TextureCache::GetWhiteTexture()
{
    return Renderer::GetResourceManager().GetWhiteTexture();
}

void TextureCache::Remove(const AssetUUID& uuid)
{
    Renderer::GetResourceManager().RemoveTexture(uuid);
}

void TextureCache::Clear()
{
    Renderer::GetResourceManager().Clear();
}

size_t TextureCache::GetSize() const
{
    return Renderer::GetResourceManager().GetTextureCount();
}

size_t TextureCache::GetCapacity() const
{
    return 512;
}
