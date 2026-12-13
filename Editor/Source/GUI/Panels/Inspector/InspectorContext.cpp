#include "editorpch.h"
#include "InspectorContext.h"
#include <algorithm>
#include <cctype>

namespace rv {

static Scene* s_CurrentScene = nullptr;
static entt::entity s_CurrentEntity = entt::null;
static TransformClipboardData s_TransformClipboard;
static ComponentClipboardData s_ComponentClipboard;
static std::string s_ComponentFilter;

void InspectorContext::SetScene(Scene* scene)
{
	s_CurrentScene = scene;
}

Scene* InspectorContext::GetScene()
{
	return s_CurrentScene;
}

void InspectorContext::SetCurrentEntity(entt::entity entity)
{
	s_CurrentEntity = entity;
}

entt::entity InspectorContext::GetCurrentEntity()
{
	return s_CurrentEntity;
}

TransformClipboardData& InspectorContext::GetTransformClipboard()
{
	return s_TransformClipboard;
}

ComponentClipboardData& InspectorContext::GetComponentClipboard()
{
	return s_ComponentClipboard;
}

void InspectorContext::SetComponentFilter(const std::string& filter)
{
	s_ComponentFilter = filter;
}

const std::string& InspectorContext::GetComponentFilter()
{
	return s_ComponentFilter;
}

bool InspectorContext::MatchesComponentFilter(const std::string& componentName)
{
	if (s_ComponentFilter.empty())
		return true;

	auto toLower = [](std::string s) {
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return s;
	};
	return toLower(componentName).find(toLower(s_ComponentFilter)) != std::string::npos;
}

} // namespace rv
