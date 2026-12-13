#pragma once
#include "Asset/AssetUUID.h"
#include "Asset/Types/TextureAsset.h"
#include "Asset/AssetManager.h"
#include "Core/GraphicsTypes.h"
#include "Math/AABB.h"
#include "glm/glm.hpp"
#include "json.hpp"

namespace rv {

using json = nlohmann::json;

struct DecalComponent
{
    AssetUUID textureUUID = AssetUUID::Invalid();
    AssetUUID normalMapUUID = AssetUUID::Invalid();
    float normalStrength = 1.0f;
    AssetUUID roughnessMapUUID = AssetUUID::Invalid();
    float roughness = 1.0f;
    float metallic = 0.0f;
    TextureFilter textureFilter = TextureFilter::Default;

    glm::vec4 color = glm::vec4(1.0f);
    float opacity = 1.0f;
    float angleCutoff = 60.0f;
    int renderOrder = 0;

    bool lit = true;
    bool receiveShadows = true;

    float upperFade = 0.0f;
    float lowerFade = 0.0f;

    bool distanceFade = false;
    float fadeStart = 40.0f;
    float fadeEnd = 50.0f;

    AABB localAABB = AABB(glm::vec3(-0.5f), glm::vec3(0.5f));
    AABB worldAABB;

    Ref<TextureAsset> GetTexture() const
    {
        if (textureUUID.IsValid())
            return AssetManager::Get().GetAsset<TextureAsset>(textureUUID);
        return nullptr;
    }

    void SetTexture(const AssetUUID& uuid) { textureUUID = uuid; }
    void ClearTexture() { textureUUID = AssetUUID::Invalid(); }

    Ref<TextureAsset> GetNormalMap() const
    {
        if (normalMapUUID.IsValid())
            return AssetManager::Get().GetAsset<TextureAsset>(normalMapUUID);
        return nullptr;
    }

    void SetNormalMap(const AssetUUID& uuid) { normalMapUUID = uuid; }
    void ClearNormalMap() { normalMapUUID = AssetUUID::Invalid(); }

    Ref<TextureAsset> GetRoughnessMap() const
    {
        if (roughnessMapUUID.IsValid())
            return AssetManager::Get().GetAsset<TextureAsset>(roughnessMapUUID);
        return nullptr;
    }

    void SetRoughnessMap(const AssetUUID& uuid) { roughnessMapUUID = uuid; }
    void ClearRoughnessMap() { roughnessMapUUID = AssetUUID::Invalid(); }

    json Serialize() const;
    void Deserialize(const json& j);
};

}
