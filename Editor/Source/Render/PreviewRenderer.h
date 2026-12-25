#pragma once
#include "Asset/AssetUUID.h"
#include <glm/glm.hpp>
#include <filesystem>
#include <memory>
#include <glad/gl.h>

namespace rv {

struct PropPreviewParams
{
    AssetUUID sourceUUID = AssetUUID::Invalid();
    bool isPrefab = false;
    AssetUUID materialOverrideUUID = AssetUUID::Invalid();
    AssetUUID albedoOverrideUUID = AssetUUID::Invalid();
    glm::vec4 tintColor = glm::vec4(1.0f);
    float alphaCutoff = 0.0f;
    bool doubleSided = false;
    bool useAlphaScissor = false;

    bool operator==(const PropPreviewParams& o) const
    {
        return sourceUUID == o.sourceUUID &&
            isPrefab == o.isPrefab &&
            materialOverrideUUID == o.materialOverrideUUID &&
            albedoOverrideUUID == o.albedoOverrideUUID &&
            tintColor == o.tintColor &&
            alphaCutoff == o.alphaCutoff &&
            doubleSided == o.doubleSided &&
            useAlphaScissor == o.useAlphaScissor;
    }
    bool operator!=(const PropPreviewParams& o) const { return !(*this == o); }
};

class PreviewRenderer
{
public:
    static PreviewRenderer& Get();

    static constexpr int PreviewSize = 128;
    static constexpr int MsaaSamples = 4;

    GLuint RenderMaterialPreview(const std::filesystem::path& path);
    GLuint RenderPrefabPreview(const std::filesystem::path& path);

    GLuint GetPropPreview(const AssetUUID& uuid, bool prefab);
    GLuint GetPropPreview(const PropPreviewParams& params);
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
