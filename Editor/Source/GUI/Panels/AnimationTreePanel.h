#pragma once
#include "EditorPanel.h"
#include "GraphEditor.h"
#include <string>
#include <vector>

namespace rv {

class Engine;
struct AnimatorComponent;
namespace Animation {
struct AnimationTree;
struct AnimLayer;
}

class AnimationTreePanel : public EditorPanel
{
public:
    AnimationTreePanel() : EditorPanel("Animation Tree", false) {}

    void Draw(Engine* engine);
    bool IsFocused() const { return m_IsFocused; }

private:
    void DrawToolbar(Engine* engine, AnimatorComponent& animator);
    void DrawParametersPanel(AnimatorComponent& animator, Animation::AnimationTree& tree);
    void DrawOverlaySettings(Engine* engine, AnimatorComponent& animator, Animation::AnimationTree& tree);
    void DrawStateInspector(AnimatorComponent& animator, Animation::AnimationTree& tree, Animation::AnimLayer& layer);

    GraphEditor::Options m_Options;
    GraphEditor::ViewState m_ViewState;
    GraphEditor::FitOnScreen m_Fit = GraphEditor::Fit_None;

    int m_ActiveLayerIndex = 0; // 0 = Base, 1 = Overlay
    int m_SelectedStateIndex = -1;
    int m_SelectedTransitionIndex = -1;
    int m_ContextNodeIndex = -1;
    bool m_OpenContextMenu = false;
    bool m_IsFocused = false;

    char m_NewParamName[64] = "Speed";
    int m_NewParamType = 0;
    char m_NewStateName[64] = "NewState";
};

} // namespace rv
