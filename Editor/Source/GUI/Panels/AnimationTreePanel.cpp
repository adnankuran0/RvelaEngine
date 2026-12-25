#include "editorpch.h"
#include "Asset/AssetRegistry.h"
#include "Asset/AssetMeta.h"
#include "Core/Path.h"
#include "GUI/Panels/AnimationTreePanel.h"
#include "EditorSelection.h"
#include "EditorUtils.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "Scene/Scene.h"
#include "Scene/Components/AnimatorComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/AnimationTreeAsset.h"
#include <imgui.h>
#include <algorithm>
#include <cstring>

namespace rv {

namespace {

struct AnimTreeGraphDelegate : public GraphEditor::Delegate
{
    Animation::AnimLayer* layer = nullptr;
    const Animation::AnimLayerRuntime* runtime = nullptr;
    int* selectedStateIndex = nullptr;
    int* contextNodeIndex = nullptr;
    bool* openContextMenu = nullptr;

    std::vector<bool> selectedFlags;

    void SyncSelection()
    {
        if (!layer) return;
        selectedFlags.assign(layer->states.size(), false);
        if (selectedStateIndex && *selectedStateIndex >= 0 && *selectedStateIndex < static_cast<int>(layer->states.size()))
            selectedFlags[*selectedStateIndex] = true;
    }

    bool AllowedLink(GraphEditor::NodeIndex from, GraphEditor::NodeIndex to) override
    {
        return from != to;
    }

    void SelectNode(GraphEditor::NodeIndex nodeIndex, bool selected) override
    {
        if (!layer || nodeIndex >= layer->states.size()) return;
        if (selectedFlags.size() != layer->states.size())
            selectedFlags.assign(layer->states.size(), false);
        selectedFlags[nodeIndex] = selected;
        if (selected && selectedStateIndex)
            *selectedStateIndex = static_cast<int>(nodeIndex);
    }

    void MoveSelectedNodes(const ImVec2 delta) override
    {
        if (!layer) return;
        for (size_t i = 0; i < layer->states.size() && i < selectedFlags.size(); ++i)
        {
            if (selectedFlags[i])
            {
                layer->states[i].editorPos.x += delta.x;
                layer->states[i].editorPos.y += delta.y;
            }
        }
    }

    void AddLink(GraphEditor::NodeIndex inputNodeIndex, GraphEditor::SlotIndex, GraphEditor::NodeIndex outputNodeIndex, GraphEditor::SlotIndex) override
    {
        if (!layer) return;
        if (inputNodeIndex >= layer->states.size() || outputNodeIndex >= layer->states.size())
            return;
        if (inputNodeIndex == outputNodeIndex)
            return;

        Animation::AnimTransition tr;
        tr.fromState = layer->states[inputNodeIndex].name;
        tr.toState = layer->states[outputNodeIndex].name;
        tr.blendDuration = 0.2f;
        layer->transitions.push_back(std::move(tr));
    }

    void DelLink(GraphEditor::LinkIndex linkIndex) override
    {
        if (!layer || linkIndex >= layer->transitions.size())
            return;
        layer->transitions.erase(layer->transitions.begin() + static_cast<ptrdiff_t>(linkIndex));
    }

    void CustomDraw(ImDrawList* drawList, ImRect rectangle, GraphEditor::NodeIndex nodeIndex) override
    {
        if (!layer || nodeIndex >= layer->states.size())
            return;

        const auto& st = layer->states[nodeIndex];
        bool isEntry = (st.name == layer->entryState);
        bool isActive = (runtime && runtime->currentStateName == st.name);

        if (isActive)
        {
            drawList->AddRect(rectangle.Min, rectangle.Max, IM_COL32(80, 230, 120, 255), 3.0f, 0, 2.5f);
            float barY = rectangle.Max.y - 6.0f;
            float barW = (rectangle.Max.x - rectangle.Min.x - 8.0f) * std::clamp(runtime->stateNormalizedTime, 0.0f, 1.0f);
            drawList->AddRectFilled(
                ImVec2(rectangle.Min.x + 4.0f, barY),
                ImVec2(rectangle.Min.x + 4.0f + barW, rectangle.Max.y - 2.0f),
                IM_COL32(80, 230, 120, 220));
        }

        const char* typeLabel = st.type == Animation::AnimStateType::Blend1D ? "Blend1D"
            : (st.type == Animation::AnimStateType::Blend2D ? "Blend2D" : "Clip");

        std::string info = isEntry ? std::string("[Entry] ") + typeLabel : std::string(typeLabel);
        if (st.type == Animation::AnimStateType::Clip && !st.clipName.empty())
            info += ": " + st.clipName;

        drawList->PushClipRect(rectangle.Min, rectangle.Max, true);
        drawList->AddText(ImVec2(rectangle.Min.x + 14.0f, rectangle.Min.y + 10.0f), IM_COL32(220, 220, 220, 255), info.c_str());
        drawList->PopClipRect();
    }

    void RightClick(GraphEditor::NodeIndex nodeIndex, GraphEditor::SlotIndex, GraphEditor::SlotIndex) override
    {
        if (contextNodeIndex)
            *contextNodeIndex = (nodeIndex == static_cast<GraphEditor::NodeIndex>(-1)) ? -1 : static_cast<int>(nodeIndex);
        if (openContextMenu)
            *openContextMenu = true;
    }

    const size_t GetTemplateCount() override { return 3; }

    const GraphEditor::Template GetTemplate(GraphEditor::TemplateIndex index) override
    {
        static const char* sInNames[] = { "In" };
        static const char* sOutNames[] = { "Out" };
        static ImU32 sColors[] = { IM_COL32(200, 200, 200, 255) };

        GraphEditor::Template t{};
        t.mInputCount = 1;
        t.mInputNames = sInNames;
        t.mInputColors = sColors;
        t.mOutputCount = 1;
        t.mOutputNames = sOutNames;
        t.mOutputColors = sColors;
        t.mBackgroundColor = IM_COL32(45, 48, 54, 240);
        t.mBackgroundColorOver = IM_COL32(58, 62, 70, 240);

        if (index == 0)      t.mHeaderColor = IM_COL32(55, 110, 180, 255); // Clip
        else if (index == 1) t.mHeaderColor = IM_COL32(55, 150, 95, 255);  // Blend1D
        else                 t.mHeaderColor = IM_COL32(130, 80, 175, 255); // Blend2D
        return t;
    }

    const size_t GetNodeCount() override
    {
        return layer ? layer->states.size() : 0;
    }

    const GraphEditor::Node GetNode(GraphEditor::NodeIndex index) override
    {
        GraphEditor::Node n{};
        if (!layer || index >= layer->states.size())
            return n;

        const auto& st = layer->states[index];
        n.mName = st.name.c_str();
        n.mTemplateIndex = static_cast<GraphEditor::TemplateIndex>(st.type);
        n.mRect = ImRect(ImVec2(st.editorPos.x, st.editorPos.y), ImVec2(st.editorPos.x + 190.0f, st.editorPos.y + 72.0f));
        n.mSelected = (index < selectedFlags.size()) ? selectedFlags[index] : false;
        return n;
    }

    const size_t GetLinkCount() override
    {
        return layer ? layer->transitions.size() : 0;
    }

    const GraphEditor::Link GetLink(GraphEditor::LinkIndex index) override
    {
        GraphEditor::Link l{};
        if (!layer || index >= layer->transitions.size())
            return l;

        const auto& tr = layer->transitions[index];
        int fromIdx = layer->FindStateIndex(tr.fromState);
        int toIdx = layer->FindStateIndex(tr.toState);
        l.mInputNodeIndex = fromIdx >= 0 ? static_cast<GraphEditor::NodeIndex>(fromIdx) : 0;
        l.mInputSlotIndex = 0;
        l.mOutputNodeIndex = toIdx >= 0 ? static_cast<GraphEditor::NodeIndex>(toIdx) : 0;
        l.mOutputSlotIndex = 0;
        return l;
    }
};

} // anonymous namespace

void AnimationTreePanel::Draw(Engine* engine)
{
    if (!m_IsOpen)
        return;

    ImGui::SetNextWindowSize(ImVec2(1050, 620), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(m_Name, &m_IsOpen))
    {
        m_IsFocused = false;
        ImGui::End();
        return;
    }

    m_IsFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    m_Options.mLineThickness = 3.0f;

    Scene* scene = engine ? &engine->GetActiveScene() : nullptr;
    entt::entity selected = EditorSelection::Get().GetPrimary();

    if (!scene || selected == entt::null || !scene->GetRegistry().valid(selected) ||
        !scene->GetRegistry().any_of<AnimatorComponent>(selected))
    {
        ImGui::TextDisabled("Select an entity with an AnimatorComponent to edit its Animation Tree.");
        ImGui::End();
        return;
    }

    auto& animator = scene->GetRegistry().get<AnimatorComponent>(selected);
    DrawToolbar(engine, animator);
    ImGui::Separator();

    if (!animator.treeAsset)
    {
        ImGui::Spacing();
        ImGui::TextDisabled("No Animation Tree (.rat) assigned to this AnimatorComponent.");
        if (ImGui::Button("Create New Animation Tree"))
        {
            if (ProjectManager::IsProjectLoaded())
            {
                std::filesystem::path outPath = ProjectManager::GetAssetDirectory() / "NewAnimationTree.rat";
                int idx = 1;
                while (std::filesystem::exists(outPath))
                    outPath = ProjectManager::GetAssetDirectory() / ("NewAnimationTree_" + std::to_string(idx++) + ".rat");

                auto& reg = AssetManager::Get().GetRegistry();
                AssetMeta meta = reg.GetOrCreateMeta(outPath);
                auto asset = CreateRef<AnimationTreeAsset>(meta.uuid);
                asset->GetTree().name = outPath.stem().string();
                if (asset->SaveToFile(outPath))
                {
                    reg.Scan(ProjectManager::GetAssetDirectory());
                    animator.SetTree(meta.uuid);
                }
            }
        }
        ImGui::End();
        return;
    }

    auto& tree = animator.treeAsset->GetTree();
    auto& activeLayer = (m_ActiveLayerIndex == 1) ? tree.overlayLayer : tree.baseLayer;

    // 3-column layout: Left (Parameters & Layer), Center (GraphEditor), Right (Inspector)
    float leftWidth = 240.0f;
    float rightWidth = 300.0f;

    ImGui::BeginChild("AnimTreeLeft", ImVec2(leftWidth, 0), true);
    DrawParametersPanel(animator, tree);
    if (m_ActiveLayerIndex == 1)
    {
        ImGui::Separator();
        DrawOverlaySettings(engine, animator, tree);
    }
    ImGui::EndChild();

    ImGui::SameLine();

    float centerWidth = ImGui::GetContentRegionAvail().x - rightWidth - ImGui::GetStyle().ItemSpacing.x;
    if (centerWidth < 200.0f) centerWidth = 200.0f;

    ImGui::BeginChild("AnimTreeGraph", ImVec2(centerWidth, 0), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        AnimTreeGraphDelegate delegate;
        delegate.layer = &activeLayer;
        delegate.runtime = &animator.treeRuntime.GetLayerRuntime(m_ActiveLayerIndex);
        delegate.selectedStateIndex = &m_SelectedStateIndex;
        delegate.contextNodeIndex = &m_ContextNodeIndex;
        delegate.openContextMenu = &m_OpenContextMenu;
        delegate.SyncSelection();

        GraphEditor::Show(delegate, m_Options, m_ViewState, true, &m_Fit);

        if (m_OpenContextMenu)
        {
            ImGui::OpenPopup("AnimTreeGraphContext");
            m_OpenContextMenu = false;
        }

        if (ImGui::BeginPopup("AnimTreeGraphContext"))
        {
            auto addState = [&](Animation::AnimStateType type, const char* baseName)
            {
                Animation::AnimState st;
                int suffix = 1;
                std::string candidate = baseName;
                while (activeLayer.FindState(candidate))
                    candidate = std::string(baseName) + "_" + std::to_string(suffix++);
                st.name = candidate;
                st.type = type;
                st.editorPos = glm::vec2(120.0f + activeLayer.states.size() * 30.0f, 120.0f + activeLayer.states.size() * 20.0f);
                if (activeLayer.states.empty())
                    activeLayer.entryState = st.name;
                activeLayer.states.push_back(std::move(st));
                m_SelectedStateIndex = static_cast<int>(activeLayer.states.size()) - 1;
            };

            if (ImGui::MenuItem("Add Clip State"))    addState(Animation::AnimStateType::Clip, "ClipState");
            if (ImGui::MenuItem("Add Blend1D State")) addState(Animation::AnimStateType::Blend1D, "Blend1D");
            if (ImGui::MenuItem("Add Blend2D State")) addState(Animation::AnimStateType::Blend2D, "Blend2D");

            if (m_ContextNodeIndex >= 0 && m_ContextNodeIndex < static_cast<int>(activeLayer.states.size()))
            {
                ImGui::Separator();
                const std::string targetName = activeLayer.states[m_ContextNodeIndex].name;
                if (ImGui::MenuItem("Set as Entry State"))
                {
                    activeLayer.entryState = targetName;
                }
                if (ImGui::MenuItem("Delete State"))
                {
                    activeLayer.transitions.erase(
                        std::remove_if(activeLayer.transitions.begin(), activeLayer.transitions.end(),
                            [&](const Animation::AnimTransition& t) {
                                return t.fromState == targetName || t.toState == targetName;
                            }),
                        activeLayer.transitions.end());
                    activeLayer.states.erase(activeLayer.states.begin() + m_ContextNodeIndex);
                    if (activeLayer.entryState == targetName)
                        activeLayer.entryState = activeLayer.states.empty() ? "" : activeLayer.states.front().name;
                    m_SelectedStateIndex = -1;
                }
            }
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("AnimTreeInspector", ImVec2(0, 0), true);
    DrawStateInspector(animator, tree, activeLayer);
    ImGui::EndChild();

    ImGui::End();
}

void AnimationTreePanel::DrawToolbar(Engine*, AnimatorComponent& animator)
{
    if (ImGui::RadioButton("Base Layer", m_ActiveLayerIndex == 0))
    {
        m_ActiveLayerIndex = 0;
        m_SelectedStateIndex = -1;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Overlay Layer", m_ActiveLayerIndex == 1))
    {
        m_ActiveLayerIndex = 1;
        m_SelectedStateIndex = -1;
    }

    ImGui::SameLine();
    if (ImGui::Button("Fit View"))
        m_Fit = GraphEditor::Fit_AllNodes;

    if (animator.treeAsset)
    {
        ImGui::SameLine();
        if (ImGui::Button("Save Tree"))
        {
            std::filesystem::path assetPath = EditorUtils::GetAssetSourcePath(animator.treeUUID);
            if (!assetPath.empty())
                animator.treeAsset->SaveToFile(assetPath);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset Runtime"))
        {
            animator.treeRuntime.InitFromTree(animator.treeAsset->GetTree());
        }
    }
}

void AnimationTreePanel::DrawParametersPanel(AnimatorComponent& animator, Animation::AnimationTree& tree)
{
    ImGui::Text("Parameters");
    ImGui::Separator();

    ImGui::SetNextItemWidth(110.0f);
    ImGui::InputText("##NewParam", m_NewParamName, sizeof(m_NewParamName));
    ImGui::SameLine();
    const char* typeItems[] = { "Float", "Bool", "Trigger" };
    ImGui::SetNextItemWidth(70.0f);
    ImGui::Combo("##NewParamType", &m_NewParamType, typeItems, 3);
    ImGui::SameLine();
    if (ImGui::Button("+"))
    {
        std::string pname = m_NewParamName;
        if (!pname.empty() && !tree.FindParam(pname))
        {
            Animation::AnimParamDef def;
            def.name = pname;
            def.type = static_cast<Animation::AnimParamType>(m_NewParamType);
            tree.parameters.push_back(def);
        }
    }

    ImGui::Spacing();
    int removeIdx = -1;
    for (int i = 0; i < static_cast<int>(tree.parameters.size()); ++i)
    {
        auto& p = tree.parameters[i];
        ImGui::PushID(i);

        if (p.type == Animation::AnimParamType::Float)
        {
            float val = animator.treeRuntime.GetFloat(p.name);
            ImGui::SetNextItemWidth(110.0f);
            if (ImGui::DragFloat(p.name.c_str(), &val, 0.05f))
            {
                p.defaultFloat = val;
                animator.treeRuntime.SetFloat(p.name, val);
            }
        }
        else if (p.type == Animation::AnimParamType::Bool)
        {
            bool val = animator.treeRuntime.GetBool(p.name);
            if (ImGui::Checkbox(p.name.c_str(), &val))
            {
                p.defaultBool = val;
                animator.treeRuntime.SetBool(p.name, val);
            }
        }
        else
        {
            if (ImGui::Button(p.name.c_str()))
                animator.treeRuntime.SetTrigger(p.name);
            ImGui::SameLine();
            ImGui::TextDisabled("(Trig)");
        }

        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 16.0f);
        if (ImGui::SmallButton("X"))
            removeIdx = i;

        ImGui::PopID();
    }

    if (removeIdx >= 0)
        tree.parameters.erase(tree.parameters.begin() + removeIdx);
}

void AnimationTreePanel::DrawOverlaySettings(Engine* engine, AnimatorComponent&, Animation::AnimationTree& tree)
{
    auto& ov = tree.overlayLayer;
    ImGui::Text("Overlay Layer");
    ImGui::Checkbox("Enabled##Overlay", &ov.enabled);

    int mode = static_cast<int>(ov.blendMode);
    const char* modes[] = { "Override", "Additive" };
    if (ImGui::Combo("Blend Mode", &mode, modes, 2))
        ov.blendMode = static_cast<Animation::AnimLayerBlendMode>(mode);

    ImGui::SliderFloat("Weight", &ov.defaultWeight, 0.0f, 1.0f);

    if (ImGui::BeginCombo("Weight Param", ov.weightParamName.empty() ? "(None)" : ov.weightParamName.c_str()))
    {
        if (ImGui::Selectable("(None)", ov.weightParamName.empty()))
            ov.weightParamName.clear();
        for (const auto& p : tree.parameters)
        {
            if (p.type == Animation::AnimParamType::Float)
            {
                if (ImGui::Selectable(p.name.c_str(), ov.weightParamName == p.name))
                    ov.weightParamName = p.name;
            }
        }
        ImGui::EndCombo();
    }

    // Root Bone Mask selector
    Scene* scene = engine ? &engine->GetActiveScene() : nullptr;
    entt::entity selected = EditorSelection::Get().GetPrimary();
    Ref<SkeletonAsset> skelAsset;
    if (scene && scene->GetRegistry().valid(selected) && scene->GetRegistry().any_of<SkeletonComponent>(selected))
        skelAsset = scene->GetRegistry().get<SkeletonComponent>(selected).GetSkeleton();

    if (skelAsset && skelAsset->IsValid())
    {
        if (ImGui::BeginCombo("Mask Root Bone", ov.boneMask.rootBoneName.empty() ? "(All Bones)" : ov.boneMask.rootBoneName.c_str()))
        {
            if (ImGui::Selectable("(All Bones)", ov.boneMask.rootBoneName.empty()))
                ov.boneMask.rootBoneName.clear();
            for (uint32_t b = 0; b < skelAsset->GetBoneCount(); ++b)
            {
                const std::string& bname = skelAsset->GetBoneName(b);
                if (ImGui::Selectable(bname.c_str(), ov.boneMask.rootBoneName == bname))
                    ov.boneMask.rootBoneName = bname;
            }
            ImGui::EndCombo();
        }
    }
    else
    {
        char buf[128];
        std::strncpy(buf, ov.boneMask.rootBoneName.c_str(), sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        if (ImGui::InputText("Mask Root Bone", buf, sizeof(buf)))
            ov.boneMask.rootBoneName = buf;
    }
}

void AnimationTreePanel::DrawStateInspector(AnimatorComponent& animator, Animation::AnimationTree& tree, Animation::AnimLayer& layer)
{
    if (m_SelectedStateIndex < 0 || m_SelectedStateIndex >= static_cast<int>(layer.states.size()))
    {
        ImGui::TextDisabled("Select a state node to inspect.\nRight-click canvas to add states.\nDrag Out -> In to create transitions.");
        return;
    }

    auto& st = layer.states[m_SelectedStateIndex];
    std::string oldName = st.name;

    ImGui::Text("State Inspector");
    ImGui::SameLine();
    auto deleteSelectedState = [&]()
    {
        const std::string targetName = st.name;
        layer.transitions.erase(
            std::remove_if(layer.transitions.begin(), layer.transitions.end(),
                [&](const Animation::AnimTransition& t) {
                    return t.fromState == targetName || t.toState == targetName;
                }),
            layer.transitions.end());
        layer.states.erase(layer.states.begin() + m_SelectedStateIndex);
        if (layer.entryState == targetName)
            layer.entryState = layer.states.empty() ? "" : layer.states.front().name;
        m_SelectedStateIndex = -1;
    };

    if (ImGui::SmallButton("Set Entry"))
    {
        layer.entryState = st.name;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete State") ||
        (m_IsFocused && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete)))
    {
        deleteSelectedState();
        return;
    }
    ImGui::Separator();

    char nameBuf[128];
    std::strncpy(nameBuf, st.name.c_str(), sizeof(nameBuf) - 1);
    nameBuf[sizeof(nameBuf) - 1] = '\0';
    if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf), ImGuiInputTextFlags_EnterReturnsTrue))
    {
        std::string newName = nameBuf;
        if (!newName.empty() && newName != oldName && !layer.FindState(newName))
        {
            st.name = newName;
            if (layer.entryState == oldName) layer.entryState = newName;
            for (auto& tr : layer.transitions)
            {
                if (tr.fromState == oldName) tr.fromState = newName;
                if (tr.toState == oldName) tr.toState = newName;
            }
        }
    }

    int stType = static_cast<int>(st.type);
    const char* stTypes[] = { "Clip", "Blend1D", "Blend2D" };
    if (ImGui::Combo("Type", &stType, stTypes, 3))
        st.type = static_cast<Animation::AnimStateType>(stType);

    ImGui::DragFloat("Speed", &st.speed, 0.05f, -5.0f, 5.0f);

    auto drawClipCombo = [&](const char* label, std::string& clipName)
    {
        if (!animator.library)
        {
            ImGui::TextDisabled("Assign Animation Library first");
            return;
        }
        if (ImGui::BeginCombo(label, clipName.empty() ? "(None)" : clipName.c_str()))
        {
            for (const auto& [cname, clip] : animator.library->GetClips())
            {
                if (ImGui::Selectable(cname.c_str(), clipName == cname))
                    clipName = cname;
            }
            ImGui::EndCombo();
        }
    };

    auto drawFloatParamCombo = [&](const char* label, std::string& paramName)
    {
        if (ImGui::BeginCombo(label, paramName.empty() ? "(None)" : paramName.c_str()))
        {
            for (const auto& p : tree.parameters)
            {
                if (p.type == Animation::AnimParamType::Float)
                {
                    if (ImGui::Selectable(p.name.c_str(), paramName == p.name))
                        paramName = p.name;
                }
            }
            ImGui::EndCombo();
        }
    };

    if (st.type == Animation::AnimStateType::Clip)
    {
        drawClipCombo("Clip", st.clipName);
    }
    else if (st.type == Animation::AnimStateType::Blend1D)
    {
        ImGui::Checkbox("Sync Normalized Time", &st.syncNormalizedTime);
        drawFloatParamCombo("Blend Param", st.blendParamX);

        if (ImGui::Button("Add 1D Point"))
            st.blend1DPoints.push_back({});

        int rm = -1;
        for (int i = 0; i < static_cast<int>(st.blend1DPoints.size()); ++i)
        {
            ImGui::PushID(i);
            drawClipCombo("Clip", st.blend1DPoints[i].clipName);
            ImGui::DragFloat("Threshold", &st.blend1DPoints[i].threshold, 0.05f);
            if (ImGui::SmallButton("Remove")) rm = i;
            ImGui::Separator();
            ImGui::PopID();
        }
        if (rm >= 0) st.blend1DPoints.erase(st.blend1DPoints.begin() + rm);
    }
    else if (st.type == Animation::AnimStateType::Blend2D)
    {
        ImGui::Checkbox("Sync Normalized Time", &st.syncNormalizedTime);
        drawFloatParamCombo("Param X", st.blendParamX);
        drawFloatParamCombo("Param Y", st.blendParamY);

        if (ImGui::Button("Add 2D Point"))
            st.blend2DPoints.push_back({});

        int rm = -1;
        for (int i = 0; i < static_cast<int>(st.blend2DPoints.size()); ++i)
        {
            ImGui::PushID(i);
            drawClipCombo("Clip", st.blend2DPoints[i].clipName);
            ImGui::DragFloat2("Pos (X,Y)", &st.blend2DPoints[i].position.x, 0.05f);
            if (ImGui::SmallButton("Remove")) rm = i;
            ImGui::Separator();
            ImGui::PopID();
        }
        if (rm >= 0) st.blend2DPoints.erase(st.blend2DPoints.begin() + rm);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Outgoing Transitions");

    int removeTrIdx = -1;
    for (int i = 0; i < static_cast<int>(layer.transitions.size()); ++i)
    {
        auto& tr = layer.transitions[i];
        if (tr.fromState != st.name) continue;

        ImGui::PushID(1000 + i);
        std::string header = "-> " + tr.toState;
        if (ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat("Blend Duration", &tr.blendDuration, 0.01f, 0.0f, 5.0f);
            ImGui::Checkbox("Has Exit Time", &tr.hasExitTime);
            if (tr.hasExitTime)
                ImGui::SliderFloat("Exit Time", &tr.exitTime, 0.0f, 1.0f);

            if (ImGui::SmallButton("+ Condition") && !tree.parameters.empty())
            {
                Animation::AnimCondition c;
                c.paramName = tree.parameters.front().name;
                tr.conditions.push_back(c);
            }

            int rmCond = -1;
            for (int cIdx = 0; cIdx < static_cast<int>(tr.conditions.size()); ++cIdx)
            {
                auto& cond = tr.conditions[cIdx];
                ImGui::PushID(cIdx);

                if (ImGui::BeginCombo("Param", cond.paramName.c_str()))
                {
                    for (const auto& p : tree.parameters)
                    {
                        if (ImGui::Selectable(p.name.c_str(), cond.paramName == p.name))
                            cond.paramName = p.name;
                    }
                    ImGui::EndCombo();
                }

                const auto* pdef = tree.FindParam(cond.paramName);
                if (pdef && pdef->type == Animation::AnimParamType::Float)
                {
                    int op = static_cast<int>(cond.op);
                    const char* ops[] = { "==", "!=", ">", ">=", "<", "<=" };
                    if (ImGui::Combo("Op", &op, ops, 6))
                        cond.op = static_cast<Animation::AnimCompareOp>(op);
                    ImGui::DragFloat("Value", &cond.floatThreshold, 0.05f);
                }
                else if (pdef && pdef->type == Animation::AnimParamType::Bool)
                {
                    ImGui::Checkbox("Expected", &cond.boolValue);
                }
                else if (pdef && pdef->type == Animation::AnimParamType::Trigger)
                {
                    ImGui::TextDisabled("Fires when trigger is set");
                }

                if (ImGui::SmallButton("Remove Cond")) rmCond = cIdx;
                ImGui::PopID();
            }
            if (rmCond >= 0) tr.conditions.erase(tr.conditions.begin() + rmCond);

            if (ImGui::SmallButton("Delete Transition"))
                removeTrIdx = i;
        }
        ImGui::PopID();
    }

    if (removeTrIdx >= 0)
        layer.transitions.erase(layer.transitions.begin() + removeTrIdx);
}

} // namespace rv
