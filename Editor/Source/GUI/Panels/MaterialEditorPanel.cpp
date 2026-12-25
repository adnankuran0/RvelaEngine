#include "editorpch.h"
#include "Renderer/GPUResourceManager.h"
#include "MaterialEditorPanel.h"
#include "Core/Engine.h"
#include "Scene/Scene.h"
#include "Scene/Components/MaterialComponent.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Asset/Types/ShaderAsset.h"
#include "Renderer/Renderer.h"
#include "Asset/Types/TextureAsset.h"
#include "AssetImporters/MaterialSerializer.h"
#include "GUI/MultiEditUI.h"
#include "GUI/Panels/Inspector/InspectorUIUtils.h"
#include "GUI/Panels/ThumbnailCache.h"
#include "GUI/Panels/AssetBrowserPanel.h"
#include "EditorUtils.h"
#include "ImGui/imgui.h"
#include "GUI/Style.h"
#include "GUI/EditorUI.h"
#include "GUI/EditorToast.h"
#include <array>
#include <algorithm>
#include <unordered_set>

namespace rv {

MaterialEditorPanel* MaterialEditorPanel::s_Instance = nullptr;

MaterialEditorPanel::MaterialEditorPanel()
    : EditorPanel("Material Editor", true)
{
    s_Instance = this;
}

void MaterialEditorPanel::OpenMaterial(AssetUUID uuid)
{
    if (s_Instance)
    {
        s_Instance->LoadMaterial(uuid);
        s_Instance->Open();
    }
}

void MaterialEditorPanel::OpenMaterial(const std::filesystem::path& path)
{
    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(path.string());
    if (uuid.IsValid())
    {
        OpenMaterial(uuid);
    }
}

void MaterialEditorPanel::OpenMaterials(const std::vector<AssetUUID>& uuids)
{
    if (s_Instance)
    {
        s_Instance->LoadMaterials(uuids);
        s_Instance->Open();
    }
}

void MaterialEditorPanel::SetMaterial(AssetUUID uuid)
{
    if (s_Instance)
    {
        s_Instance->LoadMaterial(uuid);
    }
}

void MaterialEditorPanel::SetMaterials(const std::vector<AssetUUID>& uuids)
{
    if (s_Instance)
    {
        s_Instance->LoadMaterials(uuids);
    }
}

AssetUUID MaterialEditorPanel::GetCurrentMaterialUUID()
{
    if (!s_Instance || s_Instance->m_Targets.empty())
        return AssetUUID::Invalid();
    return s_Instance->m_Targets.front().uuid;
}

void MaterialEditorPanel::Reset()
{
    if (s_Instance)
    {
        s_Instance->m_Targets.clear();
        s_Instance->m_IsDirty = false;
        s_Instance->m_PendingAutoSave = false;
    }
}

void MaterialEditorPanel::LoadMaterial(AssetUUID uuid)
{
    if (!uuid.IsValid())
    {
        if (m_PendingAutoSave && m_AutoSave)
            SaveCurrentMaterials();
        m_Targets.clear();
        m_IsDirty = false;
        m_PendingAutoSave = false;
        return;
    }

    if (m_Targets.size() == 1 && m_Targets[0].uuid == uuid && m_Targets[0].asset)
        return;

    LoadMaterials({ uuid });
}

void MaterialEditorPanel::LoadMaterials(const std::vector<AssetUUID>& uuids)
{
    std::vector<AssetUUID> uniqueUUIDs;
    uniqueUUIDs.reserve(uuids.size());
    std::unordered_set<AssetUUID> seen;
    for (const auto& uuid : uuids)
    {
        if (uuid.IsValid() && seen.insert(uuid).second)
            uniqueUUIDs.push_back(uuid);
    }

    if (uniqueUUIDs.empty())
    {
        if (m_PendingAutoSave && m_AutoSave)
            SaveCurrentMaterials();
        m_Targets.clear();
        m_IsDirty = false;
        m_PendingAutoSave = false;
        return;
    }

    if (uniqueUUIDs.size() == m_Targets.size())
    {
        bool same = true;
        for (size_t i = 0; i < uniqueUUIDs.size(); ++i)
        {
            if (m_Targets[i].uuid != uniqueUUIDs[i] || !m_Targets[i].asset)
            {
                same = false;
                break;
            }
        }
        if (same)
            return;
    }

    if (m_PendingAutoSave && m_AutoSave)
        SaveCurrentMaterials();

    m_Targets.clear();
    m_Targets.reserve(uniqueUUIDs.size());

    auto& assetMgr = AssetManager::Get();
    auto& registry = assetMgr.GetRegistry();

    for (const auto& uuid : uniqueUUIDs)
    {
        auto path = registry.GetPath(uuid);
        auto asset = assetMgr.GetAsset<MaterialAsset>(uuid);
        if (asset)
            m_Targets.push_back({ uuid, asset, path });
    }

    m_IsDirty = false;
    m_PendingAutoSave = false;
}

bool MaterialEditorPanel::SaveCurrentMaterials()
{
    if (m_Targets.empty())
        return false;

    bool allSucceeded = true;
    for (const auto& target : m_Targets)
    {
        if (!target.asset || target.path.empty())
        {
            allSucceeded = false;
            continue;
        }

        if (MaterialSerializer::Save(target.asset, target.path))
            ThumbnailCache::Get().Invalidate(target.path);
        else
            allSucceeded = false;
    }

    if (allSucceeded)
        m_IsDirty = false;
    m_PendingAutoSave = false;
    return allSucceeded;
}

void MaterialEditorPanel::RevertCurrentMaterials()
{
    for (const auto& target : m_Targets)
    {
        if (target.asset && !target.path.empty())
        {
            MaterialSerializer::Load(target.asset, target.path);
            target.asset->BumpVersion();
        }
    }
    m_IsDirty = false;
    m_PendingAutoSave = false;
}

void MaterialEditorPanel::MarkDirty(Engine* engine)
{
    m_IsDirty = true;
    std::unordered_set<AssetUUID> dirtyUUIDs;
    dirtyUUIDs.reserve(m_Targets.size());

    for (const auto& target : m_Targets)
    {
        if (target.asset)
            target.asset->BumpVersion();
        if (target.uuid.IsValid())
            dirtyUUIDs.insert(target.uuid);
    }

    if (m_AutoSave)
        m_PendingAutoSave = true;

    if (engine && !dirtyUUIDs.empty())
    {
        auto& reg = engine->GetActiveScene().GetRegistry();
        auto view = reg.view<MaterialComponent>();
        for (auto e : view)
        {
            auto& mc = view.get<MaterialComponent>(e);
            if (dirtyUUIDs.find(mc.GetMaterialUUID()) != dirtyUUIDs.end())
                mc.GetInstance().RebuildCache();
        }
    }
}

void MaterialEditorPanel::Draw(Engine* engine)
{
    if (!m_IsOpen)
        return;

    m_Targets.erase(
        std::remove_if(m_Targets.begin(), m_Targets.end(), [](const MaterialEditTarget& t) {
            return !t.asset || t.path.empty() || !std::filesystem::exists(t.path);
        }),
        m_Targets.end()
    );

    if (m_Targets.empty())
    {
        auto selected = AssetBrowserPanel::GetSelectedPrimaryPath();
        if (!selected.empty() && std::filesystem::exists(selected) && !std::filesystem::is_directory(selected))
        {
            if (selected.extension() == ".rmat")
            {
                AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(selected.string());
                if (uuid.IsValid())
                    LoadMaterial(uuid);
            }
        }
    }

    std::string title = "Material Editor###MaterialEditor";
    ImGui::SetNextWindowSize(ImVec2(420.0f, 600.0f), ImGuiCond_FirstUseEver);

    if (!ImGui::Begin(title.c_str(), nullptr, ImGuiWindowFlags_MenuBar))
    {
        ImGui::End();
        return;
    }

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
        {
            std::string pathStr((const char*)payload->Data);
            if (pathStr.ends_with(".rmat"))
            {
                AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
                if (uuid.IsValid())
                    LoadMaterial(uuid);
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (m_Targets.empty())
    {
        ImVec2 size = ImGui::GetContentRegionAvail();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (size.y * 0.35f));
        const char* msg = "Select a material in the Asset Browser to edit.";
        float textWidth = ImGui::CalcTextSize(msg).x;
        if (textWidth < size.x)
            ImGui::SetCursorPosX((size.x - textWidth) * 0.5f);
        ImGui::TextDisabled("%s", msg);

        ImGui::End();
        return;
    }

    const bool multiEdit = IsMultiEdit();

    {
        float availWidth = ImGui::GetContentRegionAvail().x;
        float saveBtnWidth = multiEdit ? 66.0f : 55.0f;
        float revertBtnWidth = multiEdit ? 74.0f : 0.0f;
        float autoSaveWidth = 90.0f;
        float spacing = 4.0f;
        float extraButtonsWidth = multiEdit ? (revertBtnWidth + spacing) : 0.0f;
        float slotWidth = std::max(100.0f, availWidth - saveBtnWidth - autoSaveWidth - extraButtonsWidth - (spacing * 2.0f));

        std::string selectorLabel = multiEdit
            ? ("Editing " + std::to_string(m_Targets.size()) + " Materials")
            : m_Targets.front().path.stem().string();

        if (ImGui::Button(selectorLabel.c_str(), ImVec2(slotWidth, 24.0f)))
            ImGui::OpenPopup("SelectMatEditorPopup");

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
            {
                std::string pathStr((const char*)payload->Data);
                if (pathStr.ends_with(".rmat"))
                {
                    AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
                    if (uuid.IsValid())
                        LoadMaterial(uuid);
                }
            }
            ImGui::EndDragDropTarget();
        }

        ImGui::SameLine(0, spacing);
        if (ImGui::Button(multiEdit ? "Save All" : "Save", ImVec2(saveBtnWidth, 24.0f)))
        {
            if (SaveCurrentMaterials())
                EditorToast::Success(multiEdit ? "Materials saved" : "Material saved");
        }

        if (multiEdit)
        {
            ImGui::SameLine(0, spacing);
            if (ImGui::Button("Revert All", ImVec2(revertBtnWidth, 24.0f)))
            {
                RevertCurrentMaterials();
                if (engine)
                {
                    std::unordered_set<AssetUUID> revertedUUIDs;
                    revertedUUIDs.reserve(m_Targets.size());
                    for (const auto& target : m_Targets)
                    {
                        if (target.uuid.IsValid())
                            revertedUUIDs.insert(target.uuid);
                    }
                    auto& reg = engine->GetActiveScene().GetRegistry();
                    auto view = reg.view<MaterialComponent>();
                    for (auto e : view)
                    {
                        auto& mc = view.get<MaterialComponent>(e);
                        if (revertedUUIDs.find(mc.GetMaterialUUID()) != revertedUUIDs.end())
                            mc.GetInstance().RebuildCache();
                    }
                }
                EditorToast::Success("Materials reverted");
            }
        }

        ImGui::SameLine(0, spacing);
        ImGui::Checkbox("Autosave", &m_AutoSave);

        if (ImGui::BeginPopup("SelectMatEditorPopup"))
        {
            static char filterBuf[128] = "";
            ImGui::TextDisabled("Select Material Asset");
            ImGui::Separator();
            if (ImGui::IsWindowAppearing())
            {
                ImGui::SetKeyboardFocusHere();
                filterBuf[0] = '\0';
            }
            UI::DrawSearchInput("##MatEditorSearch", filterBuf, sizeof(filterBuf), "Search material...", 320.0f);
            ImGui::Separator();

            auto matList = EditorUtils::GetAvailableMaterialAssets();
            std::string filterStr = filterBuf;
            std::transform(filterStr.begin(), filterStr.end(), filterStr.begin(), ::tolower);

            ImGui::BeginChild("MatEditorListScroll", ImVec2(320.0f, 240.0f), true);
            for (const auto& item : matList)
            {
                std::string itemLower = item.name + " " + item.path;
                std::transform(itemLower.begin(), itemLower.end(), itemLower.begin(), ::tolower);
                if (!filterStr.empty() && itemLower.find(filterStr) == std::string::npos)
                    continue;

                bool isSelected = (!multiEdit && m_Targets.front().uuid == item.uuid);
                std::string displayLabel = item.name + " (" + item.path + ")";
                if (ImGui::Selectable(displayLabel.c_str(), isSelected))
                {
                    LoadMaterial(item.uuid);
                    ImGui::CloseCurrentPopup();
                }
                if (isSelected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndChild();
            ImGui::EndPopup();
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (!multiEdit)
    {
        ImTextureID matThumb = 0;
        const auto& matPath = m_Targets.front().path;
        if (!matPath.empty())
            matThumb = ThumbnailCache::Get().GetThumbnail(matPath);

        float previewSize = 48.0f;
        float startY = ImGui::GetCursorPosY();

        if (matThumb != 0)
        {
            ImGui::Image(matThumb, ImVec2(previewSize, previewSize));
            ImGui::SameLine(0.0f, 10.0f);
        }

        std::string matName = matPath.stem().string();
        if (matThumb != 0)
            ImGui::SetCursorPosY(startY + (previewSize - ImGui::GetTextLineHeight()) * 0.5f);
        ImGui::TextUnformatted(matName.c_str());
        if (matThumb != 0)
            ImGui::SetCursorPosY(startY + previewSize);
    }
    else
    {
        ImGui::TextDisabled("%zu materials selected (mixed fields show '-')", m_Targets.size());
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    auto DrawMultiTextureSlot = [&](const char* label, const char* idSuffix,
        auto getUUID, auto setTex)
    {
        auto mv = UI::EvaluateMultiValue(m_Targets, getUUID);
        AssetUUID slotUUID = mv.isMixed ? AssetUUID::Invalid() : mv.value;
        UI::PropertyLabel(label);
        if (UI::DrawTextureSlot(idSuffix, mv.isMixed ? "Mixed (Drop Texture)" : "None (Drop Texture)", slotUUID))
        {
            UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) {
                setTex(t.asset.get(), slotUUID);
            });
            MarkDirty(engine);
        }
    };

    auto shaderMV = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->customShaderUUID; });
    const bool shaderMixed = shaderMV.isMixed;
    const bool hasCommonCustomShader = !shaderMixed && shaderMV.value.IsValid();

    {
        if (UI::BeginPropertyTable("MatShaderTable"))
        {
            UI::PropertyLabel("Shader");
            std::string shaderBtnLabel = "Default (PBR)";
            if (shaderMixed)
            {
                shaderBtnLabel = "Mixed";
            }
            else if (shaderMV.value.IsValid())
            {
                auto sPath = AssetManager::Get().GetRegistry().GetPath(shaderMV.value);
                if (!sPath.empty())
                    shaderBtnLabel = sPath.filename().string();
                else
                    shaderBtnLabel = "Shader Asset";
            }

            const bool showClear = shaderMixed || shaderMV.value.IsValid();
            float sClearWidth = showClear ? 26.0f : 0.0f;
            float sSlotWidth = showClear ? ImGui::GetContentRegionAvail().x - sClearWidth : -FLT_MIN;

            ImGui::Button(shaderBtnLabel.c_str(), ImVec2(sSlotWidth, 22.0f));
            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                {
                    std::string pathStr((const char*)payload->Data);
                    if (pathStr.ends_with(".rshader"))
                    {
                        AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
                        if (uuid.IsValid())
                        {
                            UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) {
                                t.asset->customShaderUUID = uuid;
                                t.asset->customUniforms.clear();
                            });
                            MarkDirty(engine);
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }

            if (showClear)
            {
                ImGui::SameLine();
                if (ImGui::Button("X##matshaderclear", ImVec2(sClearWidth - 4.0f, 22.0f)))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) {
                        t.asset->customShaderUUID = AssetUUID::Invalid();
                        t.asset->customUniforms.clear();
                    });
                    MarkDirty(engine);
                }
            }

            UI::EndPropertyTable();
        }

        if (shaderMixed)
        {
            ImGui::Spacing();
            ImGui::TextDisabled("Select materials with the same shader or assign a common shader above to edit shader parameters.");
        }
        else if (hasCommonCustomShader)
        {
            Ref<ShaderAsset> shaderAsset = AssetManager::Get().GetAsset<ShaderAsset>(shaderMV.value);
            if (shaderAsset)
            {
                ImGui::Spacing();
                ImGui::TextUnformatted("Shader Status:");
                ImGui::SameLine();
                if (shaderAsset->compileSuccess)
                {
                    ImGui::TextColored(shaderAsset->isLit ? ImVec4(0.3f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.85f, 0.2f, 1.0f),
                        shaderAsset->isLit ? "[Lit - PBR]" : "[Unlit]");
                }
                else
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "[Compile Error]");
                }

                ImGui::SameLine();
                if (ImGui::SmallButton("Recompile##matshaderrecompile"))
                {
                    auto sPath = AssetManager::Get().GetRegistry().GetPath(shaderMV.value);
                    shaderAsset->ReloadSource(sPath);
                    Renderer::GetResourceManager().GetOrCompileShader(shaderAsset);
                }

                if (!shaderAsset->compileSuccess && !shaderAsset->compileError.empty())
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
                    ImGui::TextWrapped("Error:\n%s", shaderAsset->compileError.c_str());
                    ImGui::PopStyleColor();
                }

                if (!shaderAsset->uniforms.empty() && ImGui::CollapsingHeader("Shader Parameters##customuniformshdr", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    if (UI::BeginPropertyTable("MatCustomUniformsTable"))
                    {
                        for (const auto& uDef : shaderAsset->uniforms)
                        {
                            if (uDef.engineTexture != EngineTextureType::None)
                                continue;

                            auto getUniform = [&](const MaterialEditTarget& t) {
                                CustomUniformValue v;
                                auto it = t.asset->customUniforms.find(uDef.name);
                                if (it != t.asset->customUniforms.end())
                                    return it->second;
                                v.type = uDef.type;
                                v.floatVal = uDef.floatVal;
                                v.intVal = uDef.intVal;
                                v.boolVal = uDef.boolVal;
                                v.vec2Val = uDef.vec2Val;
                                v.vec3Val = uDef.vec3Val;
                                v.vec4Val = uDef.vec4Val;
                                v.textureUUID = uDef.textureUUID;
                                return v;
                            };

                            UI::PropertyLabel(uDef.displayName.c_str());
                            CustomUniformValue uVal = getUniform(m_Targets[0]);
                            bool changed = false;
                            std::string uId = "##cu_" + uDef.name;

                            switch (uDef.type)
                            {
                            case ShaderUniformType::Float:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).floatVal; });
                                uVal.floatVal = mv.value;
                                if (uDef.hasRange)
                                    changed = UI::MixedSliderFloat(uId.c_str(), uVal.floatVal, uDef.minVal, uDef.maxVal, mv.isMixed);
                                else
                                    changed = UI::MixedDragFloat(uId.c_str(), uVal.floatVal, 0.05f, 0.0f, 0.0f, mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Int:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).intVal; });
                                uVal.intVal = mv.value;
                                changed = UI::MixedDragInt(uId.c_str(), uVal.intVal, 1.0f, 0, 0, mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Bool:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).boolVal; });
                                uVal.boolVal = mv.value;
                                changed = UI::MixedCheckbox(uId.c_str(), uVal.boolVal, mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Vec2:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).vec2Val; });
                                uVal.vec2Val = mv.value;
                                changed = UI::MixedDragFloat2(uId.c_str(), &uVal.vec2Val[0], 0.05f, mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Color3:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).vec3Val; });
                                uVal.vec3Val = mv.value;
                                changed = UI::MixedColorEdit3(uId.c_str(), &uVal.vec3Val[0], mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Vec3:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).vec3Val; });
                                uVal.vec3Val = mv.value;
                                changed = UI::MixedDragFloat3(uId.c_str(), &uVal.vec3Val[0], 0.05f, mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Color4:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).vec4Val; });
                                uVal.vec4Val = mv.value;
                                changed = UI::MixedColorEdit4(uId.c_str(), &uVal.vec4Val[0], mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Vec4:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).vec4Val; });
                                uVal.vec4Val = mv.value;
                                changed = UI::MixedDragFloat4(uId.c_str(), &uVal.vec4Val[0], 0.05f, mv.isMixed);
                                break;
                            }
                            case ShaderUniformType::Texture2D:
                            {
                                auto mv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) { return getUniform(t).textureUUID; });
                                uVal.textureUUID = mv.value;
                                std::string texLabel = mv.isMixed ? "Mixed" : "Texture";
                                if (!mv.isMixed && uVal.textureUUID.IsValid())
                                {
                                    std::string fn = EditorUtils::GetAssetFileName(uVal.textureUUID);
                                    if (!fn.empty())
                                        texLabel = fn;
                                }
                                ImGui::Button((texLabel + uId).c_str(), ImVec2(-FLT_MIN, 22.0f));
                                if (ImGui::BeginDragDropTarget())
                                {
                                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                                    {
                                        std::string pathStr((const char*)payload->Data);
                                        static constexpr std::array exts = { ".png", ".jpg", ".jpeg", ".tga", ".hdr", ".rtex" };
                                        bool isImage = std::any_of(exts.begin(), exts.end(), [&](const char* e) { return pathStr.ends_with(e); });
                                        if (isImage)
                                        {
                                            AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
                                            if (uuid.IsValid())
                                            {
                                                uVal.textureUUID = uuid;
                                                changed = true;
                                            }
                                        }
                                    }
                                    ImGui::EndDragDropTarget();
                                }
                                break;
                            }
                            }

                            if (changed)
                            {
                                UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) {
                                    t.asset->customUniforms[uDef.name] = uVal;
                                });
                                MarkDirty(engine);
                            }
                        }
                        UI::EndPropertyTable();
                    }
                }
            }
        }
    }

    if (!shaderMixed && !shaderMV.value.IsValid())
    {
        if (ImGui::CollapsingHeader("Transparency##transphdr"))
        {
            if (UI::BeginPropertyTable("TransparencyTable"))
            {
                UI::PropertyLabel("Mode");
                const char* transModes[] = { "Opaque", "Alpha", "Alpha Scissor", "Depth Prepass" };
                auto tmodeMV = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return static_cast<int>(t.asset->transparencyMode); });
                if (UI::MixedCombo("##tmode", tmodeMV.value, transModes, 4, tmodeMV.isMixed))
                {
                    auto mode = static_cast<TransparencyMode>(tmodeMV.value);
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->transparencyMode = mode; });
                    MarkDirty(engine);
                }

                const bool showCutoff = !tmodeMV.isMixed && (static_cast<TransparencyMode>(tmodeMV.value) == TransparencyMode::AlphaScissor || static_cast<TransparencyMode>(tmodeMV.value) == TransparencyMode::DepthPrepass);
                if (showCutoff)
                {
                    UI::PropertyLabel("Alpha Cutoff");
                    auto mv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->alphaCutoff; });
                    if (UI::MixedSliderFloat("##acutoff", mv.value, 0.0f, 1.0f, mv.isMixed, "%.2f"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->alphaCutoff = mv.value; });
                        MarkDirty(engine);
                    }
                }

                const bool showBlend = !tmodeMV.isMixed && (static_cast<TransparencyMode>(tmodeMV.value) == TransparencyMode::Alpha || static_cast<TransparencyMode>(tmodeMV.value) == TransparencyMode::DepthPrepass);
                if (showBlend)
                {
                    UI::PropertyLabel("Blend Mode");
                    const char* blendModes[] = { "Mix", "Add", "Subtract", "Multiply" };
                    auto bmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return static_cast<int>(t.asset->blendMode); });
                    if (UI::MixedCombo("##bmode", bmv.value, blendModes, 4, bmv.isMixed))
                    {
                        auto mode = static_cast<BlendMode>(bmv.value);
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->blendMode = mode; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Render Queue Offset");
                    auto rqmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->renderQueueOffset; });
                    if (UI::MixedDragInt("##rqoffset", rqmv.value, 1.0f, -100, 100, rqmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->renderQueueOffset = rqmv.value; });
                        MarkDirty(engine);
                    }
                }

                UI::PropertyLabel("Cull Mode");
                const char* cullModes[] = { "Back", "Front", "Disabled" };
                auto cmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return static_cast<int>(t.asset->cullMode); });
                if (UI::MixedCombo("##cmode", cmv.value, cullModes, 3, cmv.isMixed))
                {
                    auto mode = static_cast<CullMode>(cmv.value);
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->cullMode = mode; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Shading##shadinghdr"))
        {
            if (UI::BeginPropertyTable("ShadingTable"))
            {
                UI::PropertyLabel("Shading Mode");
                const char* shadingModes[] = { "Lit", "Toon", "Unshaded" };
                constexpr ShadingMode kShadingModeOrder[] = { ShadingMode::Lit, ShadingMode::Toon, ShadingMode::Unshaded };
                auto smv = UI::EvaluateMultiValue(m_Targets, [&](const MaterialEditTarget& t) {
                    for (int i = 0; i < 3; ++i)
                    {
                        if (kShadingModeOrder[i] == t.asset->shadingMode)
                            return i;
                    }
                    return 0;
                });
                if (UI::MixedCombo("##smode", smv.value, shadingModes, 3, smv.isMixed))
                {
                    auto mode = kShadingModeOrder[smv.value];
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->shadingMode = mode; });
                    MarkDirty(engine);
                }

                const bool showReceiveShadows = !smv.isMixed && (kShadingModeOrder[smv.value] == ShadingMode::Lit || kShadingModeOrder[smv.value] == ShadingMode::Toon);
                if (showReceiveShadows)
                {
                    UI::PropertyLabel("Receive Shadows");
                    auto rsmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->receiveShadows; });
                    if (UI::MixedCheckbox("##rshadows", rsmv.value, rsmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->receiveShadows = rsmv.value; });
                        MarkDirty(engine);
                    }
                }

                if (!smv.isMixed && kShadingModeOrder[smv.value] == ShadingMode::Toon)
                {
                    UI::PropertyLabel("Shade Color");
                    auto scmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->toonShadeColor; });
                    if (UI::MixedColorEdit3("##toonshadecol", &scmv.value[0], scmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->toonShadeColor = scmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Shadow Threshold");
                    auto thmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->toonThreshold; });
                    if (UI::MixedSliderFloat("##toonthresh", thmv.value, -1.0f, 1.0f, thmv.isMixed, "%.2f"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->toonThreshold = thmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Shadow Smoothness");
                    auto smthmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->toonSmoothness; });
                    if (UI::MixedSliderFloat("##toonsmooth", smthmv.value, 0.001f, 1.0f, smthmv.isMixed, "%.3f"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->toonSmoothness = smthmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Specular Strength");
                    auto spcmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->toonSpecularStrength; });
                    if (UI::MixedSliderFloat("##toonspec", spcmv.value, 0.0f, 2.0f, spcmv.isMixed, "%.2f"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->toonSpecularStrength = spcmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Rim Color");
                    auto rcmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->toonRimColor; });
                    if (UI::MixedColorEdit3("##toonrimcol", &rcmv.value[0], rcmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->toonRimColor = rcmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Rim Strength");
                    auto rstr = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->toonRimStrength; });
                    if (UI::MixedSliderFloat("##toonrimstr", rstr.value, 0.0f, 2.0f, rstr.isMixed, "%.2f"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->toonRimStrength = rstr.value; });
                        MarkDirty(engine);
                    }
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Albedo"))
        {
            if (UI::BeginPropertyTable("AlbedoTable"))
            {
                DrawMultiTextureSlot("Texture", "alb",
                    [](const MaterialEditTarget& t) { return t.asset->albedoTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->albedoTextureUUID = u; a->useAlbedoMap = u.IsValid(); });

                UI::PropertyLabel("Color");
                auto mv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->albedoColor; });
                if (UI::MixedColorEdit4("##albedocol", &mv.value[0], mv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->albedoColor = mv.value; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Normal"))
        {
            if (UI::BeginPropertyTable("NormalTable"))
            {
                DrawMultiTextureSlot("Texture", "nrm",
                    [](const MaterialEditTarget& t) { return t.asset->normalTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->normalTextureUUID = u; a->useNormalMap = u.IsValid(); });

                UI::PropertyLabel("Scale");
                auto mv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->normalScale; });
                if (UI::MixedSliderFloat("##nrmscl", mv.value, -10.0f, 10.0f, mv.isMixed, "%.2f"))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->normalScale = mv.value; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Roughness##rhdr"))
        {
            if (UI::BeginPropertyTable("RoughnessTable"))
            {
                DrawMultiTextureSlot("Texture", "rgh",
                    [](const MaterialEditTarget& t) { return t.asset->roughnessTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->roughnessTextureUUID = u; a->useRoughnessMap = u.IsValid(); });

                UI::PropertyLabel("Roughness");
                auto mv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->roughness; });
                if (UI::MixedSliderFloat("##rghval", mv.value, 0.0f, 1.0f, mv.isMixed, "%.2f"))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->roughness = mv.value; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Metallic##mhdr"))
        {
            if (UI::BeginPropertyTable("MetallicTable"))
            {
                DrawMultiTextureSlot("Texture", "mtl",
                    [](const MaterialEditTarget& t) { return t.asset->metallicTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->metallicTextureUUID = u; a->useMetallicMap = u.IsValid(); });

                UI::PropertyLabel("Metallic");
                auto mmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->metallic; });
                if (UI::MixedSliderFloat("##mtlval", mmv.value, 0.0f, 1.0f, mmv.isMixed, "%.2f"))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->metallic = mmv.value; });
                    MarkDirty(engine);
                }

                UI::PropertyLabel("Specular");
                auto smv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->specular; });
                if (UI::MixedSliderFloat("##spcval", smv.value, 0.0f, 1.0f, smv.isMixed, "%.2f"))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->specular = smv.value; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Displacement"))
        {
            if (UI::BeginPropertyTable("HeightTable"))
            {
                DrawMultiTextureSlot("Texture", "hgt",
                    [](const MaterialEditTarget& t) { return t.asset->heightTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->heightTextureUUID = u; a->useHeightMap = u.IsValid(); });

                UI::PropertyLabel("Scale");
                auto smv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->heightScale; });
                if (UI::MixedSliderFloat("##hgtscl", smv.value, 0.0f, 0.5f, smv.isMixed, "%.3f"))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->heightScale = smv.value; });
                    MarkDirty(engine);
                }

                UI::PropertyLabel("Invert Height");
                auto imv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->invertHeight; });
                if (UI::MixedCheckbox("##invhgt", imv.value, imv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->invertHeight = imv.value; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("AO##aohdr"))
        {
            if (UI::BeginPropertyTable("AOTable"))
            {
                DrawMultiTextureSlot("Texture", "ao",
                    [](const MaterialEditTarget& t) { return t.asset->aoTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->aoTextureUUID = u; a->useAOMap = u.IsValid(); });

                UI::PropertyLabel("AO");
                auto mv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->ao; });
                if (UI::MixedSliderFloat("##aoval", mv.value, 0.0f, 1.0f, mv.isMixed, "%.2f"))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->ao = mv.value; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("ARM##armhdr"))
        {
            if (UI::BeginPropertyTable("ARMTable"))
            {
                UI::PropertyLabel("Use ARM Map");
                auto mv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->useARMMap; });
                if (UI::MixedCheckbox("##usearm", mv.value, mv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->useARMMap = mv.value; });
                    MarkDirty(engine);
                }

                DrawMultiTextureSlot("ARM Map", "arm",
                    [](const MaterialEditTarget& t) { return t.asset->armTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->armTextureUUID = u; a->useARMMap = u.IsValid(); });

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Emissive"))
        {
            if (UI::BeginPropertyTable("EmissiveTable"))
            {
                DrawMultiTextureSlot("Emissive Map", "emissive",
                    [](const MaterialEditTarget& t) { return t.asset->emissiveTextureUUID; },
                    [](MaterialAsset* a, AssetUUID u) { a->emissiveTextureUUID = u; a->useEmissiveMap = u.IsValid(); });

                UI::PropertyLabel("Color");
                auto cmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->emissiveColor; });
                if (UI::MixedColorEdit3("##emcol", &cmv.value[0], cmv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->emissiveColor = cmv.value; });
                    MarkDirty(engine);
                }

                UI::PropertyLabel("Intensity");
                auto imv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->emissiveIntensity; });
                if (UI::MixedSliderFloat("##emint", imv.value, 0.0f, 20.0f, imv.isMixed, "%.1f"))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->emissiveIntensity = imv.value; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Subsurface Scattering##ssshdr"))
        {
            if (UI::BeginPropertyTable("SSSTable"))
            {
                UI::PropertyLabel("Enabled");
                auto emv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->subsurfScatterEnabled; });
                if (UI::MixedCheckbox("##sssenabled", emv.value, emv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->subsurfScatterEnabled = emv.value; });
                    MarkDirty(engine);
                }

                if (!emv.isMixed && emv.value)
                {
                    UI::PropertyLabel("Strength");
                    auto smv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->subsurfScatterStrength; });
                    if (UI::MixedSliderFloat("##sssstrength", smv.value, 0.0f, 1.0f, smv.isMixed, "%.2f"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->subsurfScatterStrength = smv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Skin Mode");
                    auto skmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->subsurfScatterSkinMode; });
                    if (UI::MixedCheckbox("##sssskinmode", skmv.value, skmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->subsurfScatterSkinMode = skmv.value; });
                        MarkDirty(engine);
                    }

                    DrawMultiTextureSlot("Strength Map", "sssmap",
                        [](const MaterialEditTarget& t) { return t.asset->subsurfScatterTextureUUID; },
                        [](MaterialAsset* a, AssetUUID u) { a->subsurfScatterTextureUUID = u; a->useSubsurfScatterMap = u.IsValid(); });
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Sampler"))
        {
            if (UI::BeginPropertyTable("SamplerTable"))
            {
                UI::PropertyLabel("Filter");
                const char* filterOptions[] = { "Default", "Nearest", "Linear", "Nearest Mipmap", "Linear Mipmap" };
                auto fmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return static_cast<int>(t.asset->samplerDesc.filter); });
                if (UI::MixedCombo("##TextureFilter", fmv.value, filterOptions, IM_ARRAYSIZE(filterOptions), fmv.isMixed))
                {
                    auto f = static_cast<TextureFilter>(fmv.value);
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->samplerDesc.filter = f; });
                    MarkDirty(engine);
                }

                UI::PropertyLabel("Repeat");
                const char* wrapOptions[] = { "Default", "Repeat", "Mirror Repeat", "Clamp to Edge", "Clamp to Border", "Mirror Clamp to Edge" };
                auto wmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return static_cast<int>(t.asset->samplerDesc.repeat); });
                if (UI::MixedCombo("##TextureWrap", wmv.value, wrapOptions, IM_ARRAYSIZE(wrapOptions), wmv.isMixed))
                {
                    auto w = static_cast<TextureWrap>(wmv.value);
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->samplerDesc.repeat = w; });
                    MarkDirty(engine);
                }

                UI::PropertyLabel("Anisotropy");
                const char* anisoOptions[] = { "Default", "Disabled", "2x", "4x", "8x", "16x" };
                auto amv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return static_cast<int>(t.asset->samplerDesc.aniso); });
                if (UI::MixedCombo("##TextureAniso", amv.value, anisoOptions, IM_ARRAYSIZE(anisoOptions), amv.isMixed))
                {
                    auto a = static_cast<TextureAnisotropy>(amv.value);
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->samplerDesc.aniso = a; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Billboard##billboardhdr"))
        {
            if (UI::BeginPropertyTable("BillboardTable"))
            {
                UI::PropertyLabel("Mode");
                const char* billboardModes[] = { "Disabled", "Spherical", "Cylindrical" };
                auto bmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return static_cast<int>(t.asset->billboardMode); });
                if (UI::MixedCombo("##bbmode", bmv.value, billboardModes, 3, bmv.isMixed))
                {
                    auto m = static_cast<BillboardMode>(bmv.value);
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->billboardMode = m; });
                    MarkDirty(engine);
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("Outline##outlinehdr"))
        {
            if (UI::BeginPropertyTable("OutlineTable"))
            {
                UI::PropertyLabel("Enabled");
                auto omv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->hasOutline; });
                if (UI::MixedCheckbox("##hasoutline", omv.value, omv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->hasOutline = omv.value; });
                    MarkDirty(engine);
                }

                if (!omv.isMixed && omv.value)
                {
                    UI::PropertyLabel("Color");
                    auto cmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->outlineColor; });
                    if (UI::MixedColorEdit4("##outlinecol", &cmv.value[0], cmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->outlineColor = cmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Width");
                    auto wmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->outlineWidth; });
                    if (UI::MixedDragFloat("##outlinewidth", wmv.value, 0.1f, 0.5f, 10.0f, wmv.isMixed, "%.1f px"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->outlineWidth = wmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Fixed Size");
                    auto fmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->outlineFixedSize; });
                    if (UI::MixedCheckbox("##outlinefixedsize", fmv.value, fmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->outlineFixedSize = fmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("X-Ray");
                    auto xmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->outlineXRay; });
                    if (UI::MixedCheckbox("##outlinexray", xmv.value, xmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->outlineXRay = xmv.value; });
                        MarkDirty(engine);
                    }
                }

                UI::EndPropertyTable();
            }
        }

        if (ImGui::CollapsingHeader("UV##uvhdr"))
        {
            if (UI::BeginPropertyTable("UVTable"))
            {
                UI::PropertyLabel("UV Offset");
                auto omv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->UVOffset; });
                if (UI::MixedDragFloat2("##uvoff", &omv.value[0], 0.05f, omv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->UVOffset = omv.value; });
                    MarkDirty(engine);
                }

                UI::PropertyLabel("UV Scale");
                auto smv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->UVScale; });
                if (UI::MixedDragFloat2("##uvscl", &smv.value[0], 0.05f, smv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->UVScale = smv.value; });
                    MarkDirty(engine);
                }

                UI::PropertyLabel("Triplanar");
                auto tmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->useTriplanar; });
                if (UI::MixedCheckbox("##triplanar", tmv.value, tmv.isMixed))
                {
                    UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->useTriplanar = tmv.value; });
                    MarkDirty(engine);
                }

                if (!tmv.isMixed && tmv.value)
                {
                    UI::PropertyLabel("World Triplanar");
                    auto wtmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->useWorldTriplanar; });
                    if (UI::MixedCheckbox("##worldtriplanar", wtmv.value, wtmv.isMixed))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->useWorldTriplanar = wtmv.value; });
                        MarkDirty(engine);
                    }

                    UI::PropertyLabel("Triplanar Sharpness");
                    auto tsmv = UI::EvaluateMultiValue(m_Targets, [](const MaterialEditTarget& t) { return t.asset->triplanarSharpness; });
                    if (UI::MixedSliderFloat("##triplanarsharpness", tsmv.value, 1.0f, 16.0f, tsmv.isMixed, "%.2f"))
                    {
                        UI::ApplyToAll(m_Targets, [&](MaterialEditTarget& t) { t.asset->triplanarSharpness = tsmv.value; });
                        MarkDirty(engine);
                    }
                }

                UI::EndPropertyTable();
            }
        }
    }

    if (m_PendingAutoSave && m_AutoSave && !ImGui::IsAnyItemActive())
        SaveCurrentMaterials();

    ImGui::End();
}

}
