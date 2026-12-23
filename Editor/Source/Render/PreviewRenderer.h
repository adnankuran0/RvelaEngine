#pragma once
#include <filesystem>
#include <memory>
#include <glad/gl.h>

namespace rv {

class AssetUUID;

class PreviewRenderer
{
public:
    static PreviewRenderer& Get();

    static constexpr int PreviewSize = 128;
    static constexpr int MsaaSamples = 4;

    GLuint RenderMaterialPreview(const std::filesystem::path& path);
    GLuint RenderPrefabPreview(const std::filesystem::path& path);

    GLuint GetPropPreview(const AssetUUID& uuid, bool prefab);
    void Shutdown();

private:
    PreviewRenderer();
    ~PreviewRenderer();
    PreviewRenderer(const PreviewRenderer&) = delete;
    PreviewRenderer& operator=(const PreviewRenderer&) = delete;

    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};

} // namespace rv
