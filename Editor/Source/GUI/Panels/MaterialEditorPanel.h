#pragma once
#include "EditorPanel.h"
#include "Asset/AssetUUID.h"
#include "Asset/Types/MaterialAsset.h"
#include "Core/Ref.h"
#include <filesystem>
#include <string>
#include <vector>

namespace rv {

class Engine;

struct MaterialEditTarget
{
    AssetUUID uuid;
    Ref<MaterialAsset> asset;
    std::filesystem::path path;
};

class MaterialEditorPanel : public EditorPanel
{
public:
    MaterialEditorPanel();
    ~MaterialEditorPanel() override = default;

    void Draw(Engine* engine);

    static void OpenMaterial(AssetUUID uuid);
    static void OpenMaterial(const std::filesystem::path& path);
    static void OpenMaterials(const std::vector<AssetUUID>& uuids);
    static void SetMaterial(AssetUUID uuid);
    static void SetMaterials(const std::vector<AssetUUID>& uuids);
    static AssetUUID GetCurrentMaterialUUID();
    static void Reset();

private:
    void LoadMaterial(AssetUUID uuid);
    void LoadMaterials(const std::vector<AssetUUID>& uuids);
    bool SaveCurrentMaterials();
    void RevertCurrentMaterials();
    void MarkDirty(Engine* engine);
    bool IsMultiEdit() const { return m_Targets.size() > 1; }

    static MaterialEditorPanel* s_Instance;

    bool m_IsDirty = false;
    bool m_AutoSave = false;
    bool m_PendingAutoSave = false;

    std::vector<MaterialEditTarget> m_Targets;
};

}
