#pragma once
#include "EditorPanel.h"
#include "entt/entt.h"
#include <string>

namespace rv {

class Engine;

class InspectorPanel : public EditorPanel
{
public:
	InspectorPanel() : EditorPanel("Inspector", true) {}

	void Draw(Engine* engine);

private:
	void DrawMultiSelection(class Scene& scene);

	bool m_Locked = false;
	entt::entity m_LockedEntity = entt::null;
	char m_ComponentFilter[128] = "";
};

}
