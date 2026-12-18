#pragma once
#include "Asset/AssetUUID.h"
#include "Renderer/MaterialInstance.h"
#include "Asset/AssetManager.h"
#include <nlohmann/json.hpp>

namespace rv {

struct MaterialComponent
{
public:
    inline static const AssetUUID s_LegacyDefaultMaterialUUID = AssetUUID::FromString("ee3dde12-6263-4f11-bb1d-812b3e196ab7");

    MaterialComponent();
    explicit MaterialComponent(const AssetUUID& uuid);

    MaterialInstance& GetInstance() { return m_Instance; }
    const MaterialInstance& GetInstance() const { return m_Instance; }

    const AssetUUID& GetMaterialUUID() const { return m_MaterialUUID; }
    bool IsDefault() const { return !m_MaterialUUID.IsValid() || m_MaterialUUID == s_LegacyDefaultMaterialUUID; }

    void SetMaterial(const AssetUUID& uuid) { Load(uuid); }
    void Reload() { Load(m_MaterialUUID); }

    glm::vec4 GetAlbedoColor() const { return m_Instance.GetAlbedoColor(); }
    void SetAlbedoColor(const glm::vec4& v) { m_Instance.SetAlbedoColor(v); }
    void ClearAlbedoColor() { m_Instance.ClearAlbedoColor(); }

    glm::vec3 GetEmissiveColor() const { return m_Instance.GetEmissiveColor(); }
    void SetEmissiveColor(const glm::vec3& v) { m_Instance.SetEmissiveColor(v); }
    void ClearEmissiveColor() { m_Instance.ClearEmissiveColor(); }

    float GetEmissiveIntensity() const { return m_Instance.GetEmissiveIntensity(); }
    void SetEmissiveIntensity(float v) { m_Instance.SetEmissiveIntensity(v); }
    void ClearEmissiveIntensity() { m_Instance.ClearEmissiveIntensity(); }

    float GetMetallic() const { return m_Instance.GetMetallic(); }
    void SetMetallic(float v) { m_Instance.SetMetallic(v); }
    void ClearMetallic() { m_Instance.ClearMetallic(); }

    float GetSpecular() const { return m_Instance.GetSpecular(); }
    void SetSpecular(float v) { m_Instance.SetSpecular(v); }
    void ClearSpecular() { m_Instance.ClearSpecular(); }

    float GetRoughness() const { return m_Instance.GetRoughness(); }
    void SetRoughness(float v) { m_Instance.SetRoughness(v); }
    void ClearRoughness() { m_Instance.ClearRoughness(); }

    float GetAO() const { return m_Instance.GetAO(); }
    void SetAO(float v) { m_Instance.SetAO(v); }
    void ClearAO() { m_Instance.ClearAO(); }

    float GetNormalScale() const { return m_Instance.GetNormalScale(); }
    void SetNormalScale(float v) { m_Instance.SetNormalScale(v); }
    void ClearNormalScale() { m_Instance.ClearNormalScale(); }

    float GetHeightScale() const { return m_Instance.GetHeightScale(); }
    void SetHeightScale(float v) { m_Instance.SetHeightScale(v); }
    void ClearHeightScale() { m_Instance.ClearHeightScale(); }

    bool GetInvertHeight() const { return m_Instance.GetInvertHeight(); }
    void SetInvertHeight(bool v) { m_Instance.SetInvertHeight(v); }
    void ClearInvertHeight() { m_Instance.ClearInvertHeight(); }

    glm::vec2 GetUVScale() const { return m_Instance.GetUVScale(); }
    void SetUVScale(const glm::vec2& v) { m_Instance.SetUVScale(v); }
    void ClearUVScale() { m_Instance.ClearUVScale(); }

    glm::vec2 GetUVOffset() const { return m_Instance.GetUVOffset(); }
    void SetUVOffset(const glm::vec2& v) { m_Instance.SetUVOffset(v); }
    void ClearUVOffset() { m_Instance.ClearUVOffset(); }

    bool GetUseTriplanar() const { return m_Instance.GetUseTriplanar(); }
    void SetUseTriplanar(bool v) { m_Instance.SetUseTriplanar(v); }
    void ClearUseTriplanar() { m_Instance.ClearUseTriplanar(); }

    bool GetUseWorldTriplanar() const { return m_Instance.GetUseWorldTriplanar(); }
    void SetUseWorldTriplanar(bool v) { m_Instance.SetUseWorldTriplanar(v); }
    void ClearUseWorldTriplanar() { m_Instance.ClearUseWorldTriplanar(); }

    float GetTriplanarSharpness() const { return m_Instance.GetTriplanarSharpness(); }
    void SetTriplanarSharpness(float v) { m_Instance.SetTriplanarSharpness(v); }
    void ClearTriplanarSharpness() { m_Instance.ClearTriplanarSharpness(); }

    TransparencyMode GetTransparencyMode() const { return m_Instance.GetTransparencyMode(); }
    void SetTransparencyMode(TransparencyMode mode) { m_Instance.SetTransparencyMode(mode); }
    void ClearTransparencyMode() { m_Instance.ClearTransparencyMode(); }

    BlendMode GetBlendMode() const { return m_Instance.GetBlendMode(); }
    void SetBlendMode(BlendMode mode) { m_Instance.SetBlendMode(mode); }
    void ClearBlendMode() { m_Instance.ClearBlendMode(); }

    CullMode GetCullMode() const { return m_Instance.GetCullMode(); }
    void SetCullMode(CullMode mode) { m_Instance.SetCullMode(mode); }
    void ClearCullMode() { m_Instance.ClearCullMode(); }

    float GetAlphaCutoff() const { return m_Instance.GetAlphaCutoff(); }
    void SetAlphaCutoff(float v) { m_Instance.SetAlphaCutoff(v); }
    void ClearAlphaCutoff() { m_Instance.ClearAlphaCutoff(); }

    int GetRenderQueueOffset() const { return m_Instance.GetRenderQueueOffset(); }
    void SetRenderQueueOffset(int v) { m_Instance.SetRenderQueueOffset(v); }
    void ClearRenderQueueOffset() { m_Instance.ClearRenderQueueOffset(); }

    ShadingMode GetShadingMode() const { return m_Instance.GetShadingMode(); }
    void SetShadingMode(ShadingMode mode) { m_Instance.SetShadingMode(mode); }
    void ClearShadingMode() { m_Instance.ClearShadingMode(); }

    bool GetReceiveShadows() const { return m_Instance.GetReceiveShadows(); }
    void SetReceiveShadows(bool v) { m_Instance.SetReceiveShadows(v); }
    void ClearReceiveShadows() { m_Instance.ClearReceiveShadows(); }

    glm::vec3 GetToonShadeColor() const { return m_Instance.GetToonShadeColor(); }
    void SetToonShadeColor(const glm::vec3& v) { m_Instance.SetToonShadeColor(v); }
    void ClearToonShadeColor() { m_Instance.ClearToonShadeColor(); }

    float GetToonThreshold() const { return m_Instance.GetToonThreshold(); }
    void SetToonThreshold(float v) { m_Instance.SetToonThreshold(v); }
    void ClearToonThreshold() { m_Instance.ClearToonThreshold(); }

    float GetToonSmoothness() const { return m_Instance.GetToonSmoothness(); }
    void SetToonSmoothness(float v) { m_Instance.SetToonSmoothness(v); }
    void ClearToonSmoothness() { m_Instance.ClearToonSmoothness(); }

    float GetToonSpecularStrength() const { return m_Instance.GetToonSpecularStrength(); }
    void SetToonSpecularStrength(float v) { m_Instance.SetToonSpecularStrength(v); }
    void ClearToonSpecularStrength() { m_Instance.ClearToonSpecularStrength(); }

    glm::vec3 GetToonRimColor() const { return m_Instance.GetToonRimColor(); }
    void SetToonRimColor(const glm::vec3& v) { m_Instance.SetToonRimColor(v); }
    void ClearToonRimColor() { m_Instance.ClearToonRimColor(); }

    float GetToonRimStrength() const { return m_Instance.GetToonRimStrength(); }
    void SetToonRimStrength(float v) { m_Instance.SetToonRimStrength(v); }
    void ClearToonRimStrength() { m_Instance.ClearToonRimStrength(); }

    BillboardMode GetBillboardMode() const { return m_Instance.GetBillboardMode(); }
    void SetBillboardMode(BillboardMode mode) { m_Instance.SetBillboardMode(mode); }
    void ClearBillboardMode() { m_Instance.ClearBillboardMode(); }

    bool GetHasOutline() const { return m_Instance.GetHasOutline(); }
    void SetHasOutline(bool v) { m_Instance.SetHasOutline(v); }
    void ClearHasOutline() { m_Instance.ClearHasOutline(); }

    glm::vec4 GetOutlineColor() const { return m_Instance.GetOutlineColor(); }
    void SetOutlineColor(const glm::vec4& v) { m_Instance.SetOutlineColor(v); }
    void ClearOutlineColor() { m_Instance.ClearOutlineColor(); }

    float GetOutlineWidth() const { return m_Instance.GetOutlineWidth(); }
    void SetOutlineWidth(float v) { m_Instance.SetOutlineWidth(v); }
    void ClearOutlineWidth() { m_Instance.ClearOutlineWidth(); }

    bool GetOutlineFixedSize() const { return m_Instance.GetOutlineFixedSize(); }
    void SetOutlineFixedSize(bool v) { m_Instance.SetOutlineFixedSize(v); }
    void ClearOutlineFixedSize() { m_Instance.ClearOutlineFixedSize(); }

    bool GetOutlineXRay() const { return m_Instance.GetOutlineXRay(); }
    void SetOutlineXRay(bool v) { m_Instance.SetOutlineXRay(v); }
    void ClearOutlineXRay() { m_Instance.ClearOutlineXRay(); }

    bool GetSubsurfScatterEnabled() const { return m_Instance.GetSubsurfScatterEnabled(); }
    void SetSubsurfScatterEnabled(bool v) { m_Instance.SetSubsurfScatterEnabled(v); }
    void ClearSubsurfScatterEnabled() { m_Instance.ClearSubsurfScatterEnabled(); }

    float GetSubsurfScatterStrength() const { return m_Instance.GetSubsurfScatterStrength(); }
    void SetSubsurfScatterStrength(float v) { m_Instance.SetSubsurfScatterStrength(v); }
    void ClearSubsurfScatterStrength() { m_Instance.ClearSubsurfScatterStrength(); }

    bool GetSubsurfScatterSkinMode() const { return m_Instance.GetSubsurfScatterSkinMode(); }
    void SetSubsurfScatterSkinMode(bool v) { m_Instance.SetSubsurfScatterSkinMode(v); }
    void ClearSubsurfScatterSkinMode() { m_Instance.ClearSubsurfScatterSkinMode(); }

    bool IsUsingAlbedoMap() const { return m_Instance.UsesAlbedoMap(); }
    bool IsUsingNormalMap() const { return m_Instance.UsesNormalMap(); }
    bool IsUsingMetallicMap() const { return m_Instance.UsesMetallicMap(); }
    bool IsUsingRoughnessMap() const { return m_Instance.UsesRoughnessMap(); }
    bool IsUsingAOMap() const { return m_Instance.UsesAOMap(); }
    bool IsUsingHeightMap() const { return m_Instance.UsesHeightMap(); }
    bool IsUsingARMMap() const { return m_Instance.UsesARMMap(); }
    bool IsUsingEmissiveMap() const { return m_Instance.UsesEmissiveMap(); }
    bool IsUsingSubsurfScatterMap() const { return m_Instance.UsesSubsurfScatterMap(); }

    Ref<TextureAsset> GetAlbedoTexture() const { return m_Instance.GetAlbedoTexture(); }
    Ref<TextureAsset> GetNormalTexture() const { return m_Instance.GetNormalTexture(); }
    Ref<TextureAsset> GetMetallicTexture() const { return m_Instance.GetMetallicTexture(); }
    Ref<TextureAsset> GetRoughnessTexture() const { return m_Instance.GetRoughnessTex(); }
    Ref<TextureAsset> GetAOTexture() const { return m_Instance.GetAOTexture(); }
    Ref<TextureAsset> GetHeightTexture() const { return m_Instance.GetHeightTexture(); }
    Ref<TextureAsset> GetARMTexture() const { return m_Instance.GetARMTexture(); }
    Ref<TextureAsset> GetEmissiveTexture() const { return m_Instance.GetEmissiveTexture(); }
    Ref<TextureAsset> GetSubsurfScatterTexture() const { return m_Instance.GetSubsurfScatterTexture(); }

    void SetAlbedoTexture(const AssetUUID& uuid) { m_Instance.SetAlbedoTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetNormalTexture(const AssetUUID& uuid) { m_Instance.SetNormalTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetMetallicTexture(const AssetUUID& uuid) { m_Instance.SetMetallicTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetRoughnessTexture(const AssetUUID& uuid) { m_Instance.SetRoughnessTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetAOTexture(const AssetUUID& uuid) { m_Instance.SetAOTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetHeightTexture(const AssetUUID& uuid) { m_Instance.SetHeightTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetARMTexture(const AssetUUID& uuid) { m_Instance.SetARMTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetEmissiveTexture(const AssetUUID& uuid) { m_Instance.SetEmissiveTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }
    void SetSubsurfScatterTexture(const AssetUUID& uuid) { m_Instance.SetSubsurfScatterTexture(AssetManager::Get().GetAsset<TextureAsset>(uuid)); }

    void ClearAlbedoTexture() { m_Instance.ClearAlbedoTexture(); }
    void ClearNormalTexture() { m_Instance.ClearNormalTexture(); }
    void ClearMetallicTexture() { m_Instance.ClearMetallicTexture(); }
    void ClearRoughnessTexture() { m_Instance.ClearRoughnessTexture(); }
    void ClearAOTexture() { m_Instance.ClearAOTexture(); }
    void ClearHeightTexture() { m_Instance.ClearHeightTexture(); }
    void ClearARMTexture() { m_Instance.ClearARMTexture(); }
    void ClearEmissiveTexture() { m_Instance.ClearEmissiveTexture(); }
    void ClearSubsurfScatterTexture() { m_Instance.ClearSubsurfScatterTexture(); }

    bool GetUseARMMap() const { return m_Instance.GetUseARMMap(); }
    void SetUseARMMap(bool v) { m_Instance.SetUseARMMap(v); }
    void ClearUseARMMap() { m_Instance.ClearUseARMMap(); }

    AssetUUID GetCustomShaderUUID() const { return m_Instance.GetCustomShaderUUID(); }
    void SetCustomShader(const AssetUUID& uuid) { m_Instance.SetCustomShader(uuid); }
    void ClearCustomShader() { m_Instance.ClearCustomShader(); }
    Ref<ShaderAsset> GetCustomShaderAsset() const { return m_Instance.GetCustomShaderAsset(); }
    bool HasCustomShader() const { return m_Instance.GetCustomShaderUUID().IsValid() && m_Instance.GetCustomShaderAsset() != nullptr; }

    CustomUniformValue GetCustomUniform(const std::string& name) const { return m_Instance.GetCustomUniform(name); }
    void SetCustomUniform(const std::string& name, const CustomUniformValue& val) { m_Instance.SetCustomUniform(name, val); }
    void ClearCustomUniform(const std::string& name) { m_Instance.ClearCustomUniform(name); }
    bool IsCustomUniformOverridden(const std::string& name) const { return m_Instance.IsCustomUniformOverridden(name); }

    void SetCustomFloat(const std::string& name, float v)
    {
        CustomUniformValue val = GetCustomUniform(name);
        val.type = ShaderUniformType::Float;
        val.floatVal = v;
        SetCustomUniform(name, val);
    }
    float GetCustomFloat(const std::string& name) const { return GetCustomUniform(name).floatVal; }

    void SetCustomInt(const std::string& name, int v)
    {
        CustomUniformValue val = GetCustomUniform(name);
        val.type = ShaderUniformType::Int;
        val.intVal = v;
        SetCustomUniform(name, val);
    }
    int GetCustomInt(const std::string& name) const { return GetCustomUniform(name).intVal; }

    void SetCustomBool(const std::string& name, bool v)
    {
        CustomUniformValue val = GetCustomUniform(name);
        val.type = ShaderUniformType::Bool;
        val.boolVal = v;
        SetCustomUniform(name, val);
    }
    bool GetCustomBool(const std::string& name) const { return GetCustomUniform(name).boolVal; }

    void SetCustomVec2(const std::string& name, const glm::vec2& v)
    {
        CustomUniformValue val = GetCustomUniform(name);
        val.type = ShaderUniformType::Vec2;
        val.vec2Val = v;
        SetCustomUniform(name, val);
    }
    glm::vec2 GetCustomVec2(const std::string& name) const { return GetCustomUniform(name).vec2Val; }

    void SetCustomVec3(const std::string& name, const glm::vec3& v)
    {
        CustomUniformValue val = GetCustomUniform(name);
        val.type = ShaderUniformType::Vec3;
        val.vec3Val = v;
        SetCustomUniform(name, val);
    }
    glm::vec3 GetCustomVec3(const std::string& name) const { return GetCustomUniform(name).vec3Val; }

    void SetCustomVec4(const std::string& name, const glm::vec4& v)
    {
        CustomUniformValue val = GetCustomUniform(name);
        val.type = ShaderUniformType::Vec4;
        val.vec4Val = v;
        SetCustomUniform(name, val);
    }
    glm::vec4 GetCustomVec4(const std::string& name) const { return GetCustomUniform(name).vec4Val; }

    void SetCustomColor(const std::string& name, const glm::vec4& v)
    {
        CustomUniformValue val = GetCustomUniform(name);
        val.type = ShaderUniformType::Color4;
        val.vec4Val = v;
        val.vec3Val = glm::vec3(v);
        SetCustomUniform(name, val);
    }

    Sampler& GetSampler() { return m_Instance.GetSampler(); }
    const Sampler& GetSampler() const { return m_Instance.GetSampler(); }

    TextureFilter GetTextureFilter() const { return m_Instance.GetTextureFilter(); }
    void SetTextureFilter(TextureFilter f) { m_Instance.SetTextureFilter(f); }
    void ClearTextureFilter() { m_Instance.ClearTextureFilter(); }

    TextureWrap GetTextureWrap() const { return m_Instance.GetTextureWrap(); }
    void SetTextureWrap(TextureWrap w) { m_Instance.SetTextureWrap(w); }
    void ClearTextureWrap() { m_Instance.ClearTextureWrap(); }

    TextureAnisotropy GetTextureAnisotropy() const { return m_Instance.GetTextureAnisotropy(); }
    void SetTextureAnisotropy(TextureAnisotropy a) { m_Instance.SetTextureAnisotropy(a); }
    void ClearTextureAnisotropy() { m_Instance.ClearTextureAnisotropy(); }

    nlohmann::json Serialize() const;
    void Deserialize(const nlohmann::json& j);

private:
    void Load(const AssetUUID& uuid);

    AssetUUID m_MaterialUUID = AssetUUID::Invalid();
    MaterialInstance m_Instance;
};

}
