#include "editorpch.h"
#include "ScriptInspectors.h"
#include "Scene/Components/ScriptComponent.h"
#include "InspectorUIUtils.h"
#include "InspectorContext.h"
#include "ImGui/imgui.h"
#include "EditorUtils.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Script/ScriptPropertyRegistry.h"
#include "Script/ScriptSignalBus.h"
#include "Script/ScriptSystem.h"
#include "Script/ScriptProperty.h"
#include "Scene/Entity.h"
#include <cstring>
#include <string>
#include <algorithm>

namespace rv {

static bool DrawEditableSelector(const char* idPrefix, const char* hint, std::string& value, const std::vector<std::string>& options)
{
	bool changed = false;
	ImGui::PushID(idPrefix);

	const float buttonWidth = 24.0f;
	const float avail = ImGui::GetContentRegionAvail().x;
	ImGui::SetNextItemWidth(std::max(40.0f, avail - buttonWidth - ImGui::GetStyle().ItemSpacing.x));

	char buf[256];
	strncpy(buf, value.c_str(), sizeof(buf));
	buf[sizeof(buf) - 1] = '\0';
	if (ImGui::InputTextWithHint("##text", hint, buf, sizeof(buf)))
	{
		value = buf;
		changed = true;
	}

	ImGui::SameLine();
	if (ImGui::Button("v", ImVec2(buttonWidth, 0.0f)))
		ImGui::OpenPopup("##options");

	if (ImGui::BeginPopup("##options"))
	{
		if (options.empty())
		{
			ImGui::TextDisabled("No options available");
		}
		else
		{
			for (const auto& opt : options)
			{
				const bool selected = (opt == value);
				if (ImGui::Selectable(opt.c_str(), selected))
				{
					value = opt;
					changed = true;
				}
			}
		}
		ImGui::EndPopup();
	}

	ImGui::PopID();
	return changed;
}

void ScriptInspectors::Draw(Scene& scene, entt::entity selectedEntity)
{
	entt::registry& registry = scene.GetRegistry();

	UI::DrawComponent<ScriptComponent>("Script", registry, selectedEntity, [&](ScriptComponent& scriptComp)
	{
		std::string scriptName = EditorUtils::GetAssetFileName(scriptComp.scriptAssetUUID);
		UI::DrawFullWidthAssetDropSlot("Script Slot", scriptName, [&](const std::string& pathStr)
		{
			if (pathStr.ends_with(".lua"))
			{
				auto& assetRegistry = AssetManager::Get().GetRegistry();
				AssetMeta scriptMeta = assetRegistry.GetOrCreateMeta(pathStr);
				AssetUUID scriptUUID = scriptMeta.uuid;

				if (scriptUUID != scriptComp.scriptAssetUUID)
				{
					scriptComp.scriptAssetUUID = scriptUUID;
					scriptComp.propertyValues = json::object();
					ScriptPropertyRegistry::InvalidateScriptPropertyDefs(scriptUUID);
				}
			}
		});

		if (!scriptComp.scriptAssetUUID.IsValid())
			return;

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();

		float availWidth = ImGui::GetContentRegionAvail().x;
		ImGui::TextDisabled("Script Properties");
		ImGui::SameLine(availWidth - 55.0f);
		const bool refreshProperties = ImGui::SmallButton("Refresh");
		if (refreshProperties)
		{
			ScriptPropertyRegistry::InvalidateScriptPropertyDefs(scriptComp.scriptAssetUUID);
		}

		ImGui::Spacing();
		const auto& propDefs = ScriptPropertyRegistry::GetScriptPropertyDefs(scriptComp.scriptAssetUUID);
		if (propDefs.empty())
		{
			ImGui::TextDisabled("No exported properties.");
		}
		else
		{
			sol::table luaInstance = scene.GetScriptSystem().GetScriptInstance(selectedEntity);

			if (UI::BeginPropertyTable("ScriptPropertiesTable", 0.40f))
			{
			for (const auto& prop : propDefs)
			{
				switch (prop.type)
				{
				case ScriptPropertyType::Float:
				{
					UI::PropertyLabel(prop.name.c_str());
					float val = prop.floatVal;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_number())
						val = scriptComp.propertyValues[prop.name].get<float>();

					std::string id = "##" + prop.name;
					bool changed = false;
					if (prop.hasRange)
						changed = ImGui::SliderFloat(id.c_str(), &val, prop.minVal, prop.maxVal, "%.2f");
					else
						changed = ImGui::DragFloat(id.c_str(), &val, prop.step, 0.0f, 0.0f, "%.2f");

					if (changed)
					{
						scriptComp.propertyValues[prop.name] = val;
						if (luaInstance.valid())
							luaInstance[prop.name] = val;
					}
					break;
				}
				case ScriptPropertyType::Int:
				{
					UI::PropertyLabel(prop.name.c_str());
					int val = prop.intVal;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_number())
						val = scriptComp.propertyValues[prop.name].get<int>();

					std::string id = "##" + prop.name;
					bool changed = false;
					if (prop.hasRange)
						changed = ImGui::SliderInt(id.c_str(), &val, static_cast<int>(prop.minVal), static_cast<int>(prop.maxVal));
					else
						changed = ImGui::DragInt(id.c_str(), &val, std::max(1.0f, prop.step));

					if (changed)
					{
						scriptComp.propertyValues[prop.name] = val;
						if (luaInstance.valid())
							luaInstance[prop.name] = val;
					}
					break;
				}
				case ScriptPropertyType::Bool:
				{
					UI::PropertyLabel(prop.name.c_str());
					bool val = prop.boolVal;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_boolean())
						val = scriptComp.propertyValues[prop.name].get<bool>();

					std::string id = "##" + prop.name;
					if (ImGui::Checkbox(id.c_str(), &val))
					{
						scriptComp.propertyValues[prop.name] = val;
						if (luaInstance.valid())
							luaInstance[prop.name] = val;
					}
					break;
				}
				case ScriptPropertyType::String:
				{
					UI::PropertyLabel(prop.name.c_str());
					std::string val = prop.stringVal;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_string())
						val = scriptComp.propertyValues[prop.name].get<std::string>();

					char buf[512];
					strncpy(buf, val.c_str(), sizeof(buf));
					buf[sizeof(buf) - 1] = '\0';
					std::string id = "##" + prop.name;
					if (ImGui::InputText(id.c_str(), buf, sizeof(buf)))
					{
						scriptComp.propertyValues[prop.name] = std::string(buf);
						if (luaInstance.valid())
							luaInstance[prop.name] = std::string(buf);
					}
					break;
				}
				case ScriptPropertyType::Vec2:
				{
					glm::vec2 val = prop.vec2Val;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_array() && scriptComp.propertyValues[prop.name].size() >= 2)
					{
						val.x = scriptComp.propertyValues[prop.name][0].get<float>();
						val.y = scriptComp.propertyValues[prop.name][1].get<float>();
					}

					glm::vec2 prevVal = val;
					UI::DrawVec2Control(prop.name.c_str(), val, 0.0f, prop.step);
					if (val != prevVal)
					{
						scriptComp.propertyValues[prop.name] = { val.x, val.y };
						if (luaInstance.valid())
							luaInstance[prop.name] = val;
					}
					break;
				}
				case ScriptPropertyType::Vec3:
				{
					glm::vec3 val = prop.vec3Val;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_array() && scriptComp.propertyValues[prop.name].size() >= 3)
					{
						val.x = scriptComp.propertyValues[prop.name][0].get<float>();
						val.y = scriptComp.propertyValues[prop.name][1].get<float>();
						val.z = scriptComp.propertyValues[prop.name][2].get<float>();
					}

					glm::vec3 prevVal = val;
					UI::DrawVec3Control(prop.name.c_str(), val, 0.0f, prop.step);
					if (val != prevVal)
					{
						scriptComp.propertyValues[prop.name] = { val.x, val.y, val.z };
						if (luaInstance.valid())
							luaInstance[prop.name] = val;
					}
					break;
				}
				case ScriptPropertyType::Vec4:
				{
					UI::PropertyLabel(prop.name.c_str());
					glm::vec4 val = prop.vec4Val;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_array() && scriptComp.propertyValues[prop.name].size() >= 4)
					{
						val.x = scriptComp.propertyValues[prop.name][0].get<float>();
						val.y = scriptComp.propertyValues[prop.name][1].get<float>();
						val.z = scriptComp.propertyValues[prop.name][2].get<float>();
						val.w = scriptComp.propertyValues[prop.name][3].get<float>();
					}

					std::string id = "##" + prop.name;
					if (ImGui::DragFloat4(id.c_str(), &val.x, prop.step, 0.0f, 0.0f, "%.2f"))
					{
						scriptComp.propertyValues[prop.name] = { val.x, val.y, val.z, val.w };
						if (luaInstance.valid())
							luaInstance[prop.name] = val;
					}
					break;
				}
				case ScriptPropertyType::Color:
				{
					UI::PropertyLabel(prop.name.c_str());
					glm::vec4 val = prop.vec4Val;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_array() && scriptComp.propertyValues[prop.name].size() >= 4)
					{
						val.r = scriptComp.propertyValues[prop.name][0].get<float>();
						val.g = scriptComp.propertyValues[prop.name][1].get<float>();
						val.b = scriptComp.propertyValues[prop.name][2].get<float>();
						val.a = scriptComp.propertyValues[prop.name][3].get<float>();
					}

					std::string id = "##" + prop.name;
					if (ImGui::ColorEdit4(id.c_str(), &val.r))
					{
						scriptComp.propertyValues[prop.name] = { val.r, val.g, val.b, val.a };
						if (luaInstance.valid())
							luaInstance[prop.name] = val;
					}
					break;
				}
				case ScriptPropertyType::AssetHandle:
				{
					UI::PropertyLabel(prop.name.c_str());
					AssetUUID val = prop.assetVal;
					if (scriptComp.propertyValues.contains(prop.name) && scriptComp.propertyValues[prop.name].is_string())
					{
						val = AssetUUID::FromString(scriptComp.propertyValues[prop.name].get<std::string>());
					}

					AssetUUID newVal = val;
					if (UI::DrawAssetSlot(prop.name.c_str(), "<Empty>", newVal, {}))
					{
						InspectorContext::ApplyEntityChange(selectedEntity,
							newVal.IsValid() ? ("Set Script Property: " + prop.name) : ("Clear Script Property: " + prop.name),
							[&]() {
								scriptComp.propertyValues[prop.name] = newVal.ToString();
								if (luaInstance.valid())
									luaInstance[prop.name] = newVal;
							});
					}
					break;
				}
				case ScriptPropertyType::Entity:
				{
					UI::PropertyLabel(prop.name.c_str());
					EntityHandle value = prop.entityVal;
					if (scriptComp.propertyValues.contains(prop.name))
					{
						const auto& propVal = scriptComp.propertyValues[prop.name];
						if (propVal.is_string())
						{
							const std::string& strVal = propVal.get<std::string>();
							if (!strVal.empty())
							{
								try { value.uuid = std::stoull(strVal); }
								catch (const std::exception&) { value = {}; }
							}
							else
							{
								value = {};
							}
						}
						else if (propVal.is_number_unsigned())
						{
							value.uuid = propVal.get<uint64_t>();
						}
						else if (propVal.is_null())
						{
							value = {};
						}
					}
					const EntityUUID originalUUID = value.uuid;

					EntityUUID newEntityUUID = value.uuid;
					if (UI::DrawEntityUUIDSlot(("EntityProp_" + prop.name).c_str(), "<None>", &scene, newEntityUUID))
					{
						value.uuid = newEntityUUID;
					}

					if (value.uuid != originalUUID)
					{
						InspectorContext::ApplyEntityChange(selectedEntity, "Set Entity Property: " + prop.name, [&]() {
							scriptComp.propertyValues[prop.name] = value.IsValid() ? std::to_string(value.uuid) : std::string{};
							Entity resolved = value.Resolve(scene);
							if (luaInstance.valid())
								luaInstance[prop.name] = resolved;
						});
					}
					break;
				}
				}
			}
			UI::EndPropertyTable();
		}
		}

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();

		std::string signalsHeader = "Incoming Signals (" + std::to_string(scriptComp.signalConnections.size()) + ")###IncomingSignals";
		ImGuiTreeNodeFlags signalHeaderFlags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap;
		bool signalsOpen = ImGui::TreeNodeEx(signalsHeader.c_str(), signalHeaderFlags);
		ImGui::SameLine(availWidth - 55.0f);
		if (ImGui::SmallButton("+ Add"))
		{
			InspectorContext::ApplyEntityChange(selectedEntity, "Add Signal Connection", [&]() {
				scriptComp.signalConnections.push_back({});
			});
		}

		if (signalsOpen)
		{
			if (scriptComp.signalConnections.empty())
			{
				ImGui::TextDisabled("No incoming signal connections.");
			}
			else
			{
				int removeIndex = -1;
				const auto& targetMethods = ScriptPropertyRegistry::GetScriptMethods(scriptComp.scriptAssetUUID);

				for (size_t i = 0; i < scriptComp.signalConnections.size(); ++i)
				{
					ImGui::PushID(static_cast<int>(i));
					const auto& conn = scriptComp.signalConnections[i];

					std::string tableId = "SignalConnTable_" + std::to_string(i);
					if (UI::BeginPropertyTable(tableId.c_str(), 0.40f))
					{
						UI::PropertyLabel("Source");
						EntityUUID newSourceUUID = conn.sourceEntityUUID;
						if (UI::DrawEntityUUIDSlot(("SignalSource_" + std::to_string(i)).c_str(), "<None>", &scene, newSourceUUID))
						{
							if (newSourceUUID != conn.sourceEntityUUID)
							{
								InspectorContext::ApplyEntityChange(selectedEntity, "Set Signal Source", [&]() {
									scriptComp.signalConnections[i].sourceEntityUUID = newSourceUUID;
								});
							}
						}

						std::vector<std::string> availableSignals;
						if (conn.sourceEntityUUID != 0)
						{
							entt::entity srcEnt = scene.GetEntityByUUID(conn.sourceEntityUUID);
							if (srcEnt != entt::null && registry.valid(srcEnt))
							{
								if (auto* srcSc = registry.try_get<ScriptComponent>(srcEnt))
								{
									if (srcSc->scriptAssetUUID.IsValid())
									{
										const auto& customSignals = ScriptPropertyRegistry::GetScriptSignals(srcSc->scriptAssetUUID);
										availableSignals.insert(availableSignals.end(), customSignals.begin(), customSignals.end());
									}
								}

								const auto builtinSignals = ScriptSignalBus::GetBuiltinSignalsForEntity(scene, srcEnt);
								for (const auto& sig : builtinSignals)
								{
									if (std::find(availableSignals.begin(), availableSignals.end(), sig) == availableSignals.end())
										availableSignals.push_back(sig);
								}
							}
						}

						UI::PropertyLabel("Signal");
						std::string editedSignal = conn.signalName;
						if (DrawEditableSelector("Signal", "Signal name...", editedSignal, availableSignals))
						{
							InspectorContext::ApplyEntityChange(selectedEntity, "Set Signal Name", [&]() {
								scriptComp.signalConnections[i].signalName = editedSignal;
							});
						}

						UI::PropertyLabel("Method");
						std::string editedMethod = conn.methodName;
						if (DrawEditableSelector("Method", "Method name...", editedMethod, targetMethods))
						{
							InspectorContext::ApplyEntityChange(selectedEntity, "Set Signal Method", [&]() {
								scriptComp.signalConnections[i].methodName = editedMethod;
							});
						}

						UI::PropertyLabel("");
						if (ImGui::SmallButton("Remove"))
							removeIndex = static_cast<int>(i);

						UI::EndPropertyTable();
					}

					if (i + 1 < scriptComp.signalConnections.size())
						ImGui::Separator();

					ImGui::PopID();
				}

				if (removeIndex >= 0)
				{
					InspectorContext::ApplyEntityChange(selectedEntity, "Remove Signal Connection", [&]() {
						scriptComp.signalConnections.erase(scriptComp.signalConnections.begin() + removeIndex);
					});
				}
			}
			ImGui::TreePop();
		}
	});
}

} // namespace rv
