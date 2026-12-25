#include "editorpch.h"
#include "Asset/AssetMeta.h"
#include "Renderer/Impostors.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/SkeletalMeshComponent.h"
#include "Scene/Components/SkeletalMeshRendererComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/UUIDComponent.h"
#include "MeshInspectors.h"
#include "InspectorUIUtils.h"
#include "InspectorContext.h"
#include "ImGui/imgui.h"
#include "EditorUtils.h"
#include "Scene/Entity.h"
#include "Scene/Components/VisibilityRangeComponent.h"
#include "Animation/AnimationSystem.h"
#include "Animation/HumanoidProfile.h"
#include "Animation/SpringBoneProfile.h"
#include "RigAutoSetup.h"
#include "Scene/Components/BlendShapeComponent.h"
#include "Scene/Components/SpringBoneComponent.h"
#include "Scene/Components/IKComponent.h"
#include "Scene/Components/BoneAttachmentComponent.h"
#include "AssetImporters/SkeletonSerializer.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <vector>
#include <string>

namespace rv {

void MeshInspectors::Draw(Scene& scene, entt::entity selectedEntity)
{
	entt::registry& registry = scene.GetRegistry();

	UI::DrawComponent<MeshComponent>("Mesh", registry, selectedEntity, [selectedEntity](MeshComponent& mesh)
	{
		static std::vector<SubAssetEntry> s_DroppedModelMeshSubs;
		static std::string s_DroppedModelName;
		static bool s_OpenDroppedModelPopup = false;

		std::string meshName = EditorUtils::GetAssetFileName(mesh.GetMeshID());
		std::string displayText = meshName.empty() ? "None (Mesh Slot)" : meshName;

		float btnHeight = 24.0f;
		float clearBtnW = mesh.GetMeshID().IsValid() ? 26.0f : 0.0f;
		float mainSlotW = ImGui::GetContentRegionAvail().x - (clearBtnW > 0 ? (clearBtnW + 4.0f) : 0.0f);

		if (ImGui::Button(displayText.c_str(), ImVec2(mainSlotW, btnHeight)))
		{
			ImGui::OpenPopup("SelectMeshPopup");
		}

		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
			{
				std::string pathStr((const char*)payload->Data);
				if (pathStr.ends_with(".obj") || pathStr.ends_with(".fbx") || pathStr.ends_with(".gltf") || pathStr.ends_with(".glb") || pathStr.ends_with(".rmesh") || pathStr.find('#') != std::string::npos)
				{
					InspectorContext::ApplyEntityChange(selectedEntity, "Assign Mesh", [&]() {
						AssetUUID directUUID = EditorUtils::ReadUUIDFromMeta(pathStr);
						if (pathStr.find('#') != std::string::npos && directUUID.IsValid())
						{
							mesh.SetMesh(directUUID);
							EditorUtils::ClearAssetFileNameCache();
							return;
						}

						auto metaPath = AssetMeta::GetMetaPath(pathStr);
						AssetMeta meta;
						if (meta.LoadFromFile(metaPath))
						{
							std::vector<SubAssetEntry> meshSubs;
							for (const auto& sub : meta.subAssets)
							{
								if (sub.uuid.IsValid() && sub.type == "Mesh")
									meshSubs.push_back(sub);
							}
							if (!meshSubs.empty())
							{
								mesh.SetMesh(meshSubs[0].uuid);
								EditorUtils::ClearAssetFileNameCache();
								if (meshSubs.size() > 1)
								{
									s_DroppedModelMeshSubs = meshSubs;
									s_DroppedModelName = std::filesystem::path(pathStr).filename().string();
									s_OpenDroppedModelPopup = true;
								}
							}
							else
							{
								if (directUUID.IsValid()) mesh.SetMesh(directUUID);
							}
						}
						else
						{
							if (directUUID.IsValid()) mesh.SetMesh(directUUID);
						}
					});
				}
			}
			ImGui::EndDragDropTarget();
		}

		if (clearBtnW > 0)
		{
			ImGui::SameLine(0, 4.0f);
			if (ImGui::Button("X##ClearMesh", ImVec2(clearBtnW, btnHeight)))
			{
				InspectorContext::ApplyEntityChange(selectedEntity, "Clear Mesh", [&]() {
					mesh.SetMesh(AssetUUID::Invalid());
					EditorUtils::ClearAssetFileNameCache();
				});
			}
		}

		if (s_OpenDroppedModelPopup)
		{
			ImGui::OpenPopup("SelectDroppedSubmeshPopup");
			s_OpenDroppedModelPopup = false;
		}

		if (ImGui::BeginPopup("SelectDroppedSubmeshPopup"))
		{
			ImGui::TextDisabled("Select Part from '%s'", s_DroppedModelName.c_str());
			ImGui::Separator();
			for (const auto& sub : s_DroppedModelMeshSubs)
			{
				bool isSelected = (mesh.GetMeshID() == sub.uuid);
				std::string partName = sub.name.empty() ? ("Mesh " + std::to_string(sub.index)) : sub.name;
				if (ImGui::Selectable(partName.c_str(), isSelected))
				{
					InspectorContext::ApplyEntityChange(selectedEntity, "Select Submesh", [&]() {
						mesh.SetMesh(sub.uuid);
						EditorUtils::ClearAssetFileNameCache();
					});
					ImGui::CloseCurrentPopup();
				}
			}
			ImGui::EndPopup();
		}

		if (ImGui::BeginPopup("SelectMeshPopup"))
		{
			static char filterText[128] = "";
			ImGui::TextDisabled("Select Mesh");
			ImGui::Separator();
			if (ImGui::IsWindowAppearing())
			{
				ImGui::SetKeyboardFocusHere();
				filterText[0] = '\0';
			}
			ImGui::SetNextItemWidth(300.0f);
			ImGui::InputTextWithHint("##MeshSearchInput", "Search mesh...", filterText, sizeof(filterText));
			ImGui::Separator();

			auto meshList = EditorUtils::GetAvailableMeshAssets(false);
			std::string filterStr = filterText;
			std::transform(filterStr.begin(), filterStr.end(), filterStr.begin(), ::tolower);

			ImGui::BeginChild("MeshListScroll", ImVec2(300.0f, 220.0f), true);
			for (const auto& item : meshList)
			{
				std::string itemLower = item.fullName;
				std::transform(itemLower.begin(), itemLower.end(), itemLower.begin(), ::tolower);
				if (!filterStr.empty() && itemLower.find(filterStr) == std::string::npos)
					continue;

				bool isSelected = (mesh.GetMeshID() == item.uuid);
				if (ImGui::Selectable(item.fullName.c_str(), isSelected))
				{
					InspectorContext::ApplyEntityChange(selectedEntity, "Select Mesh", [&]() {
						mesh.SetMesh(item.uuid);
						EditorUtils::ClearAssetFileNameCache();
					});
					ImGui::CloseCurrentPopup();
				}
				if (isSelected)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndChild();

			if (ImGui::Button("Cancel", ImVec2(-FLT_MIN, 22.0f)))
				ImGui::CloseCurrentPopup();

			ImGui::EndPopup();
		}
	});

	UI::DrawComponent<SkeletalMeshComponent>("Skeletal Mesh", registry, selectedEntity, [selectedEntity](SkeletalMeshComponent& mesh)
	{
		static std::vector<SubAssetEntry> s_DroppedSkelModelMeshSubs;
		static std::string s_DroppedSkelModelName;
		static bool s_OpenDroppedSkelModelPopup = false;

		std::string skelMeshName = EditorUtils::GetAssetFileName(mesh.GetMeshID());
		std::string displayText = skelMeshName.empty() ? "None (Skeletal Mesh Slot)" : skelMeshName;

		float btnHeight = 24.0f;
		float clearBtnW = mesh.GetMeshID().IsValid() ? 26.0f : 0.0f;
		float mainSlotW = ImGui::GetContentRegionAvail().x - (clearBtnW > 0 ? (clearBtnW + 4.0f) : 0.0f);

		if (ImGui::Button(displayText.c_str(), ImVec2(mainSlotW, btnHeight)))
		{
			ImGui::OpenPopup("SelectSkelMeshPopup");
		}

		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
			{
				std::string pathStr((const char*)payload->Data);
				if (pathStr.ends_with(".obj") || pathStr.ends_with(".fbx") || pathStr.ends_with(".gltf") || pathStr.ends_with(".glb") || pathStr.ends_with(".rskmesh") || pathStr.find('#') != std::string::npos)
				{
					InspectorContext::ApplyEntityChange(selectedEntity, "Assign Skeletal Mesh", [&]() {
						AssetUUID directUUID = EditorUtils::ReadUUIDFromMeta(pathStr);
						if (pathStr.find('#') != std::string::npos && directUUID.IsValid())
						{
							mesh.SetMesh(directUUID);
							EditorUtils::ClearAssetFileNameCache();
							return;
						}

						auto metaPath = AssetMeta::GetMetaPath(pathStr);
						AssetMeta meta;
						if (meta.LoadFromFile(metaPath))
						{
							std::vector<SubAssetEntry> meshSubs;
							for (const auto& sub : meta.subAssets)
							{
								if (sub.uuid.IsValid() && sub.type == "SkeletalMesh")
									meshSubs.push_back(sub);
							}
							if (!meshSubs.empty())
							{
								mesh.SetMesh(meshSubs[0].uuid);
								EditorUtils::ClearAssetFileNameCache();
								if (meshSubs.size() > 1)
								{
									s_DroppedSkelModelMeshSubs = meshSubs;
									s_DroppedSkelModelName = std::filesystem::path(pathStr).filename().string();
									s_OpenDroppedSkelModelPopup = true;
								}
							}
							else
							{
								if (directUUID.IsValid()) mesh.SetMesh(directUUID);
							}
						}
						else
						{
							if (directUUID.IsValid()) mesh.SetMesh(directUUID);
						}
					});
				}
			}
			ImGui::EndDragDropTarget();
		}

		if (clearBtnW > 0)
		{
			ImGui::SameLine(0, 4.0f);
			if (ImGui::Button("X##ClearSkelMesh", ImVec2(clearBtnW, btnHeight)))
			{
				InspectorContext::ApplyEntityChange(selectedEntity, "Clear Skeletal Mesh", [&]() {
					mesh.SetMesh(AssetUUID::Invalid());
					EditorUtils::ClearAssetFileNameCache();
				});
			}
		}

		if (s_OpenDroppedSkelModelPopup)
		{
			ImGui::OpenPopup("SelectDroppedSkelSubmeshPopup");
			s_OpenDroppedSkelModelPopup = false;
		}

		if (ImGui::BeginPopup("SelectDroppedSkelSubmeshPopup"))
		{
			ImGui::TextDisabled("Select Part from '%s'", s_DroppedSkelModelName.c_str());
			ImGui::Separator();
			for (const auto& sub : s_DroppedSkelModelMeshSubs)
			{
				bool isSelected = (mesh.GetMeshID() == sub.uuid);
				std::string partName = sub.name.empty() ? ("Mesh " + std::to_string(sub.index)) : sub.name;
				if (ImGui::Selectable(partName.c_str(), isSelected))
				{
					InspectorContext::ApplyEntityChange(selectedEntity, "Select Skeletal Submesh", [&]() {
						mesh.SetMesh(sub.uuid);
						EditorUtils::ClearAssetFileNameCache();
					});
					ImGui::CloseCurrentPopup();
				}
			}
			ImGui::EndPopup();
		}

		if (ImGui::BeginPopup("SelectSkelMeshPopup"))
		{
			static char filterText[128] = "";
			ImGui::TextDisabled("Select Skeletal Mesh");
			ImGui::Separator();
			if (ImGui::IsWindowAppearing())
			{
				ImGui::SetKeyboardFocusHere();
				filterText[0] = '\0';
			}
			ImGui::SetNextItemWidth(300.0f);
			ImGui::InputTextWithHint("##SkelSearchInput", "Search skeletal mesh...", filterText, sizeof(filterText));
			ImGui::Separator();

			auto meshList = EditorUtils::GetAvailableMeshAssets(true);
			std::string filterStr = filterText;
			std::transform(filterStr.begin(), filterStr.end(), filterStr.begin(), ::tolower);

			ImGui::BeginChild("SkelMeshListScroll", ImVec2(300.0f, 220.0f), true);
			for (const auto& item : meshList)
			{
				std::string itemLower = item.fullName;
				std::transform(itemLower.begin(), itemLower.end(), itemLower.begin(), ::tolower);
				if (!filterStr.empty() && itemLower.find(filterStr) == std::string::npos)
					continue;

				bool isSelected = (mesh.GetMeshID() == item.uuid);
				if (ImGui::Selectable(item.fullName.c_str(), isSelected))
				{
					InspectorContext::ApplyEntityChange(selectedEntity, "Select Skeletal Mesh", [&]() {
						mesh.SetMesh(item.uuid);
						EditorUtils::ClearAssetFileNameCache();
					});
					ImGui::CloseCurrentPopup();
				}
				if (isSelected)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndChild();

			if (ImGui::Button("Cancel", ImVec2(-FLT_MIN, 22.0f)))
				ImGui::CloseCurrentPopup();

			ImGui::EndPopup();
		}
	});

	UI::DrawComponent<SkeletonComponent>("Skeleton", registry, selectedEntity, [&](SkeletonComponent& skelComp)
	{
		std::string currentAssetName = EditorUtils::GetAssetFileName(skelComp.GetSkeletonID());
		UI::DrawFullWidthAssetDropSlot("Skeleton Asset Slot", currentAssetName, [&](const std::string& pathStr)
		{
			if (pathStr.ends_with(".rskeleton") || pathStr.ends_with(".fbx"))
			{
				AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
				if (uuid.IsValid()) skelComp.SetSkeleton(uuid);
				else LOG_ERROR("Could not find UUID for skeleton: {}", pathStr);
			}
		});

		auto skelAsset = skelComp.GetSkeleton();
		if (skelAsset && skelAsset->IsValid())
		{
			ImGui::Spacing();
			if (UI::BeginPropertyTable("SkeletonInfoTable"))
			{
				UI::PropertyLabel("Bone Count");
				ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%u bones", skelAsset->GetBoneCount());

				UI::PropertyLabel("Runtime State");
				if (skelComp.isInitialized)
					ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.3f, 1.0f), "Initialized (Active)");
				else
					ImGui::TextColored(ImVec4(0.9f, 0.4f, 0.2f, 1.0f), "Not Initialized");

				UI::PropertyLabel("Skinning Palette");
				ImGui::Text("%zu / 100 matrices", skelComp.skinningPalette.size());

				UI::PropertyLabel("Humanoid Rig");
				const auto& humanoid = skelAsset->GetHumanoidProfile();
				if (humanoid.isHumanoid)
					ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.3f, 1.0f), "Humanoid (%zu / %zu bones)",
						humanoid.GetMappedBoneCount(), HumanoidProfile::BoneCount);
				else
					ImGui::TextDisabled("Non-Humanoid (%zu / %zu bones)",
						humanoid.GetMappedBoneCount(), HumanoidProfile::BoneCount);

				UI::EndPropertyTable();
			}

			ImGui::Spacing();
			if (ImGui::Button("Reset to Bind Pose", ImVec2(-FLT_MIN, 24.0f)))
			{
				skelComp.InitFromAsset();
			}

			if (ImGui::CollapsingHeader("Humanoid Mapping"))
			{
				auto& profile = skelAsset->GetHumanoidProfile();
				if (ImGui::Checkbox("Auto T-Pose Calibration", &profile.autoTPoseCalibration))
				{
					scene.GetAnimationSystem().InvalidateRetargetCache();
				}

				float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
				if (ImGui::Button("Auto Detect", ImVec2(halfW, 24.0f)))
				{
					bool keepTPose = profile.autoTPoseCalibration;
					profile = HumanoidProfile::AutoDetect(*skelAsset);
					profile.autoTPoseCalibration = keepTPose;
					scene.GetAnimationSystem().InvalidateRetargetCache();
				}
				ImGui::SameLine();
				if (ImGui::Button("Save .rskeleton", ImVec2(halfW, 24.0f)))
				{
					std::filesystem::path skelPath = EditorUtils::GetAssetSourcePath(skelComp.GetSkeletonID());
					if (!skelPath.empty() && SkeletonSerializer::Save(skelAsset, skelPath))
					{
						LOG_INFO("Saved skeleton humanoid mapping: {}", skelPath.string());
					}
					else
					{
						LOG_ERROR("Failed to save .rskeleton for UUID: {}", skelComp.GetSkeletonID().ToString());
					}
				}

				ImGui::BeginChild("HumanoidMappingRegion", ImVec2(-FLT_MIN, 220.0f), true);
				const uint32_t boneCount = skelAsset->GetBoneCount();
				if (UI::BeginPropertyTable("HumanoidBonesTable"))
				{
					for (size_t hbIdx = 0; hbIdx < HumanoidProfile::BoneCount; ++hbIdx)
					{
						auto hb = static_cast<HumanoidBone>(hbIdx);
						const char* hbName = HumanoidProfile::GetHumanoidBoneName(hb);
						int32_t currentIdx = profile.GetBoneIndex(hb);
						std::string currentBoneName = (currentIdx >= 0 && static_cast<uint32_t>(currentIdx) < boneCount)
							? skelAsset->GetBoneName(static_cast<uint32_t>(currentIdx))
							: "<None>";

						UI::PropertyLabel(hbName);
						ImGui::PushID(static_cast<int>(hbIdx));
						ImGui::SetNextItemWidth(-FLT_MIN);
						if (ImGui::BeginCombo("##BoneSlot", currentBoneName.c_str()))
						{
							if (ImGui::Selectable("<None>", currentIdx < 0))
							{
								profile.SetBoneIndex(hb, -1);
								scene.GetAnimationSystem().InvalidateRetargetCache();
							}
							for (uint32_t b = 0; b < boneCount; ++b)
							{
								bool isSelected = (currentIdx == static_cast<int32_t>(b));
								const std::string& bName = skelAsset->GetBoneName(b);
								if (ImGui::Selectable(bName.c_str(), isSelected))
								{
									profile.SetBoneIndex(hb, static_cast<int32_t>(b));
									scene.GetAnimationSystem().InvalidateRetargetCache();
								}
								if (isSelected)
									ImGui::SetItemDefaultFocus();
							}
							ImGui::EndCombo();
						}
						ImGui::PopID();
					}
					UI::EndPropertyTable();
				}
				ImGui::EndChild();
			}

			if (ImGui::CollapsingHeader("Spring Bones"))
			{
				auto& sb = skelAsset->GetSpringBoneProfile();
				bool sbDirty = false;
				const uint32_t boneCount = skelAsset->GetBoneCount();

				if (ImGui::Checkbox("Enable Spring Bones", &sb.enabled))
					sbDirty = true;

				auto runSpringBoneAutoSetup = [&](AutoSetupMode mode)
				{
					auto res = RigAutoSetup::AutoSetupSpringBones(*skelAsset, sb, mode);
					sbDirty = true;
					if (!registry.all_of<SpringBoneComponent>(selectedEntity))
						registry.emplace<SpringBoneComponent>(selectedEntity);
					LOG_INFO("Auto Setup Spring Bones: +{} groups, +{} colliders", res.groupsAdded, res.collidersAdded);
				};

				if (ImGui::Button("Auto Setup Spring Bones", ImVec2(-FLT_MIN, 24.0f)))
				{
					if (RigAutoSetup::HasExistingSpringBoneSetup(sb))
						ImGui::OpenPopup("AutoSetupSpringBonesConfirm");
					else
						runSpringBoneAutoSetup(AutoSetupMode::Replace);
				}

				if (ImGui::BeginPopupModal("AutoSetupSpringBonesConfirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
				{
					ImGui::TextUnformatted("Existing Spring Bone groups or colliders were found.");
					ImGui::TextUnformatted("How would you like to apply Auto Setup?");
					ImGui::Spacing();
					if (ImGui::Button("Replace", ImVec2(110.0f, 0.0f)))
					{
						runSpringBoneAutoSetup(AutoSetupMode::Replace);
						ImGui::CloseCurrentPopup();
					}
					ImGui::SameLine();
					if (ImGui::Button("Merge (Add Missing)", ImVec2(150.0f, 0.0f)))
					{
						runSpringBoneAutoSetup(AutoSetupMode::Merge);
						ImGui::CloseCurrentPopup();
					}
					ImGui::SameLine();
					if (ImGui::Button("Cancel", ImVec2(90.0f, 0.0f)))
					{
						ImGui::CloseCurrentPopup();
					}
					ImGui::EndPopup();
				}

				if (ImGui::Button("Save Spring Bones to .rskeleton", ImVec2(-FLT_MIN, 24.0f)))
				{
					std::filesystem::path skelPath = EditorUtils::GetAssetSourcePath(skelComp.GetSkeletonID());
					if (!skelPath.empty() && SkeletonSerializer::Save(skelAsset, skelPath))
					{
						LOG_INFO("Saved skeleton spring bones: {}", skelPath.string());
					}
					else
					{
						LOG_ERROR("Failed to save .rskeleton for UUID: {}", skelComp.GetSkeletonID().ToString());
					}
				}

				ImGui::Spacing();
				ImGui::Text("Spring Groups (%zu)", sb.groups.size());
				ImGui::SameLine();
				if (ImGui::SmallButton("+ Add Group"))
				{
					SpringBoneGroup newGrp;
					newGrp.name = "Group " + std::to_string(sb.groups.size() + 1);
					sb.groups.push_back(std::move(newGrp));
					sbDirty = true;
				}

				int removeGrpIdx = -1;
				for (int i = 0; i < static_cast<int>(sb.groups.size()); ++i)
				{
					auto& grp = sb.groups[i];
					ImGui::PushID(i);

					uint32_t matchedCount = 0;
					for (uint32_t b = 0; b < boneCount; ++b)
					{
						if (SpringBoneGroup::MatchBonePattern(grp.bonePattern, skelAsset->GetBoneName(b)))
							++matchedCount;
					}

					std::string headerLabel = (grp.name.empty() ? ("Group #" + std::to_string(i)) : grp.name)
						+ " [" + std::to_string(matchedCount) + " match" + (matchedCount == 1 ? "" : "es") + "]";
					bool open = ImGui::TreeNodeEx("##SpringGroupNode", ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_AllowOverlap, "%s", headerLabel.c_str());
					ImGui::SameLine(ImGui::GetContentRegionAvail().x - 20.0f);
					if (ImGui::SmallButton("X"))
						removeGrpIdx = i;

					if (open)
					{
						ImGui::TextDisabled("Presets:");
						ImGui::SameLine();
						if (ImGui::SmallButton("Hair")) { grp.ApplyPreset(SpringBonePreset::Hair); sbDirty = true; }
						ImGui::SameLine();
						if (ImGui::SmallButton("Cloth")) { grp.ApplyPreset(SpringBonePreset::Cloth); sbDirty = true; }
						ImGui::SameLine();
						if (ImGui::SmallButton("Soft Body")) { grp.ApplyPreset(SpringBonePreset::SoftBody); sbDirty = true; }

						if (UI::BeginPropertyTable("SpringGroupTable"))
						{
							UI::PropertyLabel("Enabled");
							if (ImGui::Checkbox("##Enabled", &grp.enabled)) sbDirty = true;

							UI::PropertyLabel("Name");
							char grpNameBuf[128];
							std::snprintf(grpNameBuf, sizeof(grpNameBuf), "%s", grp.name.c_str());
							ImGui::SetNextItemWidth(-FLT_MIN);
							if (ImGui::InputText("##GroupName", grpNameBuf, sizeof(grpNameBuf)))
							{
								grp.name = grpNameBuf;
								sbDirty = true;
							}

							UI::PropertyLabel("Bone Pattern");
							char patternBuf[128];
							std::snprintf(patternBuf, sizeof(patternBuf), "%s", grp.bonePattern.c_str());
							ImGui::SetNextItemWidth(-FLT_MIN);
							if (ImGui::InputText("##BonePattern", patternBuf, sizeof(patternBuf)))
							{
								grp.bonePattern = patternBuf;
								sbDirty = true;
							}
							if (ImGui::IsItemHovered())
								ImGui::SetTooltip("Exact bone name or wildcard with * (e.g. J_Sec_Hair*, J_Sec_*_Bust1)");

							UI::PropertyLabel("Pick Bone");
							ImGui::SetNextItemWidth(-FLT_MIN);
							if (ImGui::BeginCombo("##PickBoneCombo", "Select..."))
							{
								for (uint32_t b = 0; b < boneCount; ++b)
								{
									const std::string& bName = skelAsset->GetBoneName(b);
									if (ImGui::Selectable(bName.c_str(), grp.bonePattern == bName))
									{
										grp.bonePattern = bName;
										sbDirty = true;
									}
								}
								ImGui::EndCombo();
							}

							UI::PropertyLabel("Include Children");
							if (ImGui::Checkbox("##IncludeChildren", &grp.includeChildren)) sbDirty = true;

							UI::PropertyLabel("Stiffness");
							if (ImGui::DragFloat("##Stiffness", &grp.stiffness, 1.0f, 1.0f, 1000.0f, "%.1f")) sbDirty = true;

							UI::PropertyLabel("Tip Stiffness Scale");
							if (ImGui::SliderFloat("##TipStiffnessScale", &grp.tipStiffnessScale, 0.05f, 2.0f, "%.2f")) sbDirty = true;

							UI::PropertyLabel("Damping");
							if (ImGui::DragFloat("##Damping", &grp.damping, 0.2f, 0.0f, 100.0f, "%.2f")) sbDirty = true;

							UI::PropertyLabel("Inertia");
							if (ImGui::SliderFloat("##Inertia", &grp.inertia, 0.0f, 1.0f, "%.2f")) sbDirty = true;

							UI::PropertyLabel("Gravity");
							if (ImGui::DragFloat("##Gravity", &grp.gravity, 0.2f, -50.0f, 50.0f, "%.2f")) sbDirty = true;

							UI::PropertyLabel("Max Angle (deg)");
							if (ImGui::SliderFloat("##MaxAngle", &grp.maxAngleDeg, 0.0f, 175.0f, "%.1f")) sbDirty = true;

							UI::PropertyLabel("Collision Radius");
							if (ImGui::DragFloat("##ColRadius", &grp.collisionRadius, 0.002f, 0.0f, 1.0f, "%.3f")) sbDirty = true;

							UI::PropertyLabel("Leaf Tip Length");
							if (ImGui::DragFloat("##TipLen", &grp.tipLength, 0.005f, 0.01f, 2.0f, "%.3f")) sbDirty = true;

							UI::PropertyLabel("Allow Stretch");
							if (ImGui::Checkbox("##AllowStretch", &grp.allowStretch)) sbDirty = true;

							if (grp.allowStretch)
							{
								UI::PropertyLabel("Max Stretch");
								if (ImGui::DragFloat("##MaxStretch", &grp.maxStretch, 0.002f, 0.0f, 0.5f, "%.3f")) sbDirty = true;
							}

							UI::EndPropertyTable();
						}
						ImGui::TreePop();
					}
					ImGui::PopID();
				}
				if (removeGrpIdx >= 0)
				{
					sb.groups.erase(sb.groups.begin() + removeGrpIdx);
					sbDirty = true;
				}

				ImGui::Spacing();
				ImGui::Separator();
				ImGui::Spacing();

				ImGui::Text("Body Colliders (%zu)", sb.colliders.size());
				ImGui::SameLine();
				if (ImGui::SmallButton("+ Add Collider"))
				{
					SpringColliderConfig newCol;
					newCol.name = "Collider " + std::to_string(sb.colliders.size() + 1);
					sb.colliders.push_back(std::move(newCol));
					sbDirty = true;
				}

				int removeColIdx = -1;
				for (int i = 0; i < static_cast<int>(sb.colliders.size()); ++i)
				{
					auto& col = sb.colliders[i];
					ImGui::PushID(10000 + i);
					std::string colLabel = col.name.empty() ? ("Collider #" + std::to_string(i)) : col.name;
					bool open = ImGui::TreeNodeEx("##SpringColliderNode", ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_AllowOverlap, "%s", colLabel.c_str());
					ImGui::SameLine(ImGui::GetContentRegionAvail().x - 20.0f);
					if (ImGui::SmallButton("X"))
						removeColIdx = i;

					if (open)
					{
						if (UI::BeginPropertyTable("SpringColliderTable"))
						{
							UI::PropertyLabel("Enabled");
							if (ImGui::Checkbox("##ColEnabled", &col.enabled)) sbDirty = true;

							UI::PropertyLabel("Name");
							char nameBuf[128];
							std::snprintf(nameBuf, sizeof(nameBuf), "%s", col.name.c_str());
							ImGui::SetNextItemWidth(-FLT_MIN);
							if (ImGui::InputText("##ColName", nameBuf, sizeof(nameBuf)))
							{
								col.name = nameBuf;
								sbDirty = true;
							}

							UI::PropertyLabel("Bone");
							const char* bonePreview = col.boneName.empty() ? "<Root>" : col.boneName.c_str();
							ImGui::SetNextItemWidth(-FLT_MIN);
							if (ImGui::BeginCombo("##ColBoneCombo", bonePreview))
							{
								if (ImGui::Selectable("<Root>", col.boneName.empty()))
								{
									col.boneName.clear();
									sbDirty = true;
								}
								for (uint32_t b = 0; b < boneCount; ++b)
								{
									const std::string& bName = skelAsset->GetBoneName(b);
									bool selected = (col.boneName == bName);
									if (ImGui::Selectable(bName.c_str(), selected))
									{
										col.boneName = bName;
										sbDirty = true;
									}
									if (selected)
										ImGui::SetItemDefaultFocus();
								}
								ImGui::EndCombo();
							}

							UI::PropertyLabel("Type");
							int typeIdx = (col.type == SpringColliderType::Capsule) ? 1 : 0;
							const char* typeItems[] = { "Sphere", "Capsule" };
							ImGui::SetNextItemWidth(-FLT_MIN);
							if (ImGui::Combo("##ColType", &typeIdx, typeItems, 2))
							{
								col.type = (typeIdx == 1) ? SpringColliderType::Capsule : SpringColliderType::Sphere;
								sbDirty = true;
							}

							UI::PropertyLabel("Offset");
							if (ImGui::DragFloat3("##ColOffset", &col.offset.x, 0.005f, -10.0f, 10.0f, "%.3f")) sbDirty = true;

							if (col.type == SpringColliderType::Capsule)
							{
								UI::PropertyLabel("End Offset");
								if (ImGui::DragFloat3("##ColEndOffset", &col.endOffset.x, 0.005f, -10.0f, 10.0f, "%.3f")) sbDirty = true;
							}

							UI::PropertyLabel("Radius");
							if (ImGui::DragFloat("##ColRadius", &col.radius, 0.005f, 0.005f, 5.0f, "%.3f")) sbDirty = true;

							UI::EndPropertyTable();
						}
						ImGui::TreePop();
					}
					ImGui::PopID();
				}
				if (removeColIdx >= 0)
				{
					sb.colliders.erase(sb.colliders.begin() + removeColIdx);
					sbDirty = true;
				}

				if (sbDirty)
				{
					skelAsset->MarkSpringBoneProfileDirty();
				}
			}

			if (ImGui::CollapsingHeader("Bone Hierarchy"))
			{
				ImGui::BeginChild("BoneTreeRegion", ImVec2(-FLT_MIN, 180.0f), true);

				uint32_t count = skelAsset->GetBoneCount();
				for (uint32_t i = 0; i < count; ++i)
				{
					int32_t parent = skelAsset->GetParentIndex(i);
					std::string boneName = skelAsset->GetBoneName(i);

					ImGui::Bullet();
					ImGui::Text("[%02u] %s", i, boneName.c_str());
					ImGui::SameLine();
					if (parent == -1)
						ImGui::TextDisabled("(Root)");
					else
						ImGui::TextDisabled("-> Parent: [%02d]", parent);
				}

				ImGui::EndChild();
			}
		}
	});

	UI::DrawComponent<BlendShapeComponent>("Blend Shapes", registry, selectedEntity, [&registry, selectedEntity](BlendShapeComponent& bsComp)
	{
		bool changed = false;

		ImGui::TextDisabled("%zu shapes", bsComp.shapes.size());
		ImGui::SameLine();
		if (ImGui::SmallButton("Reset All"))
		{
			bsComp.ResetAllWeights();
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Scan Meshes"))
		{
			const uint64_t prevVer = bsComp.version;
			bsComp.SyncFromHierarchy(registry, selectedEntity);
			if (bsComp.version != prevVer)
				changed = true;
		}

		static char s_BlendShapeFilter[128] = "";
		ImGui::SetNextItemWidth(-1.0f);
		ImGui::InputTextWithHint("##BlendShapeFilter", "Search blend shapes...", s_BlendShapeFilter, sizeof(s_BlendShapeFilter));

		std::string filterLower(s_BlendShapeFilter);
		std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

		const bool useScrollChild = bsComp.shapes.size() > 10;
		if (useScrollChild)
			ImGui::BeginChild("##BlendShapeScroll", ImVec2(0.0f, 300.0f), true);

		if (bsComp.shapes.empty())
		{
			ImGui::TextDisabled("No blend shapes found. Click 'Scan Meshes' or reimport the model.");
		}
		else if (UI::BeginPropertyTable("BlendShapeCompTable"))
		{
			for (size_t i = 0; i < bsComp.shapes.size(); ++i)
			{
				auto& entry = bsComp.shapes[i];
				if (!filterLower.empty())
				{
					std::string nameLower = entry.name;
					std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(),
						[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					if (nameLower.find(filterLower) == std::string::npos)
						continue;
				}

				ImGui::PushID(static_cast<int>(i));
				UI::PropertyLabel(entry.name.c_str());
				if (ImGui::SliderFloat("##Weight", &entry.weight, 0.0f, 1.0f, "%.2f"))
				{
					++bsComp.version;
					changed = true;
				}
				ImGui::PopID();
			}
			UI::EndPropertyTable();
		}

		if (useScrollChild)
			ImGui::EndChild();

		if (changed)
		{
			if (Scene* s = InspectorContext::GetScene())
				s->SetDirty(true);
		}
	});

	UI::DrawComponent<SpringBoneComponent>("Spring Bone", registry, selectedEntity, [](SpringBoneComponent& sbComp)
	{
		bool changed = false;
		if (UI::BeginPropertyTable("SpringBoneCompTable"))
		{
			UI::PropertyLabel("Enabled");
			if (ImGui::Checkbox("##Enabled", &sbComp.enabled)) changed = true;

			UI::PropertyLabel("Weight");
			if (ImGui::SliderFloat("##Weight", &sbComp.weight, 0.0f, 1.0f, "%.2f")) changed = true;

			UI::PropertyLabel("Stiffness Scale");
			if (ImGui::DragFloat("##StiffnessScale", &sbComp.stiffnessScale, 0.02f, 0.0f, 5.0f, "%.2f")) changed = true;

			UI::PropertyLabel("Gravity Scale");
			if (ImGui::DragFloat("##GravityScale", &sbComp.gravityScale, 0.02f, -5.0f, 5.0f, "%.2f")) changed = true;

			UI::PropertyLabel("Max Distance");
			if (ImGui::DragFloat("##MaxDistance", &sbComp.maxSimulationDistance, 0.5f, 0.0f, 500.0f, "%.1f")) changed = true;
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("0 = unlimited");

			UI::PropertyLabel("External Force");
			if (ImGui::DragFloat3("##ExternalForce", &sbComp.externalForce.x, 0.1f, -50.0f, 50.0f, "%.2f")) changed = true;

			UI::EndPropertyTable();
		}
		if (changed)
		{
			if (Scene* s = InspectorContext::GetScene())
				s->SetDirty(true);
		}
	});

	UI::DrawComponent<IKComponent>("IK", registry, selectedEntity, [&registry, selectedEntity](IKComponent& ik)
	{
		bool changed = false;
		Ref<SkeletonAsset> skelAsset;
		if (auto* skelComp = registry.try_get<SkeletonComponent>(selectedEntity))
			skelAsset = skelComp->GetSkeleton();

		auto drawBoneField = [&](const char* label, const char* id, std::string& boneName)
		{
			UI::PropertyLabel(label);
			if (skelAsset && skelAsset->IsValid())
			{
				const char* preview = boneName.empty() ? "<None>" : boneName.c_str();
				if (ImGui::BeginCombo(id, preview))
				{
					if (ImGui::Selectable("<None>", boneName.empty()))
					{
						boneName.clear();
						changed = true;
					}
					uint32_t count = skelAsset->GetBoneCount();
					for (uint32_t i = 0; i < count; ++i)
					{
						const std::string& bName = skelAsset->GetBoneName(i);
						bool selected = (boneName == bName);
						if (ImGui::Selectable(bName.c_str(), selected))
						{
							boneName = bName;
							changed = true;
						}
						if (selected)
							ImGui::SetItemDefaultFocus();
					}
					ImGui::EndCombo();
				}
			}
			else
			{
				char buf[128] = {};
				std::snprintf(buf, sizeof(buf), "%s", boneName.c_str());
				if (ImGui::InputText(id, buf, sizeof(buf)))
				{
					boneName = buf;
					changed = true;
				}
			}
		};

		auto drawEntityTargetField = [&](const char* label, const char* id, uint64_t& entityUUID)
		{
			UI::PropertyLabel(label);
			std::string preview = "<None>";
			Scene* curScene = InspectorContext::GetScene();
			if (curScene && entityUUID != 0)
			{
				entt::entity e = curScene->GetEntityByUUID(EntityUUID(entityUUID));
				if (e != entt::null && registry.valid(e))
				{
					if (auto* tag = registry.try_get<TagComponent>(e))
						preview = tag->tag;
					else
						preview = std::to_string(entityUUID);
				}
			}
			if (ImGui::BeginCombo(id, preview.c_str()))
			{
				if (ImGui::Selectable("<None>", entityUUID == 0))
				{
					entityUUID = 0;
					changed = true;
				}
				auto view = registry.view<UUIDComponent>();
				for (auto e : view)
				{
					uint64_t uuid = static_cast<uint64_t>(view.get<UUIDComponent>(e).uuid);
					std::string name = std::to_string(uuid);
					if (auto* tag = registry.try_get<TagComponent>(e))
						name = tag->tag;
					bool selected = (entityUUID == uuid);
					ImGui::PushID(static_cast<int>(uuid & 0x7FFFFFFF));
					if (ImGui::Selectable(name.c_str(), selected))
					{
						entityUUID = uuid;
						changed = true;
					}
					if (selected)
						ImGui::SetItemDefaultFocus();
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
				{
					if (payload->DataSize == sizeof(entt::entity))
					{
						entt::entity dropped = *static_cast<const entt::entity*>(payload->Data);
						if (registry.valid(dropped))
						{
							if (auto* u = registry.try_get<UUIDComponent>(dropped))
							{
								entityUUID = static_cast<uint64_t>(u->uuid);
								changed = true;
							}
						}
					}
				}
				ImGui::EndDragDropTarget();
			}
			if (entityUUID != 0)
			{
				ImGui::SameLine();
				ImGui::PushID(id);
				if (ImGui::SmallButton("X"))
				{
					entityUUID = 0;
					changed = true;
				}
				ImGui::PopID();
			}
		};

		if (UI::BeginPropertyTable("IKGeneralTable"))
		{
			UI::PropertyLabel("Enabled");
			if (ImGui::Checkbox("##IKEnabled", &ik.enabled)) changed = true;

			UI::PropertyLabel("Weight");
			if (ImGui::SliderFloat("##IKWeight", &ik.weight, 0.0f, 1.0f, "%.2f")) changed = true;

			UI::EndPropertyTable();
		}

		if (ImGui::CollapsingHeader("Foot IK", ImGuiTreeNodeFlags_DefaultOpen))
		{
			auto& f = ik.footIK;
			const bool hasValidSkeleton = (skelAsset && skelAsset->IsValid());
			auto runFootIKAutoSetup = [&](AutoSetupMode mode)
			{
				if (!hasValidSkeleton)
					return;
				auto res = RigAutoSetup::AutoSetupFootIK(*skelAsset, f, mode);
				changed = true;
				LOG_INFO("Auto Setup Foot IK: {} bones assigned", res.bonesAssigned);
			};

			if (!hasValidSkeleton)
				ImGui::BeginDisabled();
			if (ImGui::Button("Auto Setup Foot IK", ImVec2(-FLT_MIN, 24.0f)))
			{
				if (RigAutoSetup::HasExistingFootIKSetup(f))
					ImGui::OpenPopup("AutoSetupFootIKConfirm");
				else
					runFootIKAutoSetup(AutoSetupMode::Replace);
			}
			if (!hasValidSkeleton)
			{
				ImGui::EndDisabled();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
					ImGui::SetTooltip("Requires a valid SkeletonComponent on this entity.");
			}

			if (ImGui::BeginPopupModal("AutoSetupFootIKConfirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
			{
				ImGui::TextUnformatted("Existing Foot IK bone assignments were found.");
				ImGui::TextUnformatted("How would you like to apply Auto Setup?");
				ImGui::Spacing();
				if (ImGui::Button("Replace", ImVec2(110.0f, 0.0f)))
				{
					runFootIKAutoSetup(AutoSetupMode::Replace);
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (ImGui::Button("Merge (Fill Empty)", ImVec2(150.0f, 0.0f)))
				{
					runFootIKAutoSetup(AutoSetupMode::Merge);
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (ImGui::Button("Cancel", ImVec2(90.0f, 0.0f)))
				{
					ImGui::CloseCurrentPopup();
				}
				ImGui::EndPopup();
			}

			ImGui::Spacing();
			if (UI::BeginPropertyTable("FootIKTable"))
			{
				UI::PropertyLabel("Enabled");
				if (ImGui::Checkbox("##FootIKEnabled", &f.enabled)) changed = true;

				UI::PropertyLabel("Weight");
				if (ImGui::SliderFloat("##FootIKWeight", &f.weight, 0.0f, 1.0f, "%.2f")) changed = true;

				drawBoneField("Pelvis Bone", "##PelvisBone", f.pelvisBone);
				drawBoneField("Left Thigh", "##LThigh", f.leftThighBone);
				drawBoneField("Left Calf", "##LCalf", f.leftCalfBone);
				drawBoneField("Left Foot", "##LFoot", f.leftFootBone);
				drawBoneField("Right Thigh", "##RThigh", f.rightThighBone);
				drawBoneField("Right Calf", "##RCalf", f.rightCalfBone);
				drawBoneField("Right Foot", "##RFoot", f.rightFootBone);

				UI::PropertyLabel("Pole Offset");
				if (ImGui::DragFloat3("##FootPoleOffset", &f.poleOffset.x, 0.05f, -5.0f, 5.0f, "%.2f")) changed = true;

				UI::PropertyLabel("Raycast Height");
				if (ImGui::DragFloat("##RaycastHeight", &f.raycastHeight, 0.02f, 0.05f, 3.0f, "%.2f")) changed = true;

				UI::PropertyLabel("Raycast Distance");
				if (ImGui::DragFloat("##RaycastDist", &f.raycastDistance, 0.02f, 0.05f, 5.0f, "%.2f")) changed = true;

				UI::PropertyLabel("Foot Height Offset");
				if (ImGui::DragFloat("##FootHeightOffset", &f.footHeightOffset, 0.005f, -0.5f, 0.5f, "%.3f")) changed = true;

				UI::PropertyLabel("Max Pelvis Offset");
				if (ImGui::DragFloat("##MaxPelvisOffset", &f.maxPelvisOffset, 0.01f, 0.0f, 1.5f, "%.2f")) changed = true;

				UI::PropertyLabel("Pelvis Smooth");
				if (ImGui::DragFloat("##PelvisSmooth", &f.pelvisSmoothSpeed, 0.5f, 0.0f, 50.0f, "%.1f")) changed = true;

				UI::PropertyLabel("Foot Smooth");
				if (ImGui::DragFloat("##FootSmooth", &f.footSmoothSpeed, 0.5f, 0.0f, 50.0f, "%.1f")) changed = true;

				UI::PropertyLabel("Foot Rot Weight");
				if (ImGui::SliderFloat("##FootRotWeight", &f.footRotationWeight, 0.0f, 1.0f, "%.2f")) changed = true;

				UI::PropertyLabel("Max Foot Angle");
				if (ImGui::SliderFloat("##MaxFootAngle", &f.maxFootAngleDeg, 0.0f, 85.0f, "%.1f deg")) changed = true;

				UI::EndPropertyTable();
			}
		}

		if (ImGui::CollapsingHeader("Two-Bone Chains"))
		{
			if (ImGui::Button("+ Add Chain"))
			{
				TwoBoneIKChain c;
				c.name = "Chain " + std::to_string(ik.twoBoneChains.size() + 1);
				ik.twoBoneChains.push_back(std::move(c));
				changed = true;
			}

			int removeIdx = -1;
			for (int i = 0; i < static_cast<int>(ik.twoBoneChains.size()); ++i)
			{
				auto& c = ik.twoBoneChains[i];
				ImGui::PushID(i);
				bool open = ImGui::TreeNodeEx("##ChainNode", ImGuiTreeNodeFlags_DefaultOpen, "%s", c.name.empty() ? "Chain" : c.name.c_str());
				if (open)
				{
					if (UI::BeginPropertyTable("TwoBoneChainTable"))
					{
						UI::PropertyLabel("Enabled");
						if (ImGui::Checkbox("##Enabled", &c.enabled)) changed = true;

						UI::PropertyLabel("Name");
						char nameBuf[64] = {};
						std::snprintf(nameBuf, sizeof(nameBuf), "%s", c.name.c_str());
						if (ImGui::InputText("##Name", nameBuf, sizeof(nameBuf)))
						{
							c.name = nameBuf;
							changed = true;
						}

						drawBoneField("Root Bone", "##RootBone", c.rootBone);
						drawBoneField("Mid Bone", "##MidBone", c.midBone);
						drawBoneField("Tip Bone", "##TipBone", c.tipBone);

						drawEntityTargetField("Target Entity", "##TargetEntity", c.targetEntityUUID);

						UI::PropertyLabel("Target Pos");
						if (ImGui::DragFloat3("##TargetPos", &c.targetPosition.x, 0.05f)) changed = true;

						UI::PropertyLabel("Use Pole");
						if (ImGui::Checkbox("##UsePole", &c.usePoleVector)) changed = true;

						if (c.usePoleVector)
						{
							UI::PropertyLabel("Pole Pos");
							if (ImGui::DragFloat3("##PolePos", &c.polePosition.x, 0.05f)) changed = true;
						}

						UI::PropertyLabel("Weight");
						if (ImGui::SliderFloat("##Weight", &c.weight, 0.0f, 1.0f, "%.2f")) changed = true;

						UI::EndPropertyTable();
					}
					if (ImGui::Button("Remove Chain"))
						removeIdx = i;
					ImGui::TreePop();
				}
				ImGui::PopID();
			}
			if (removeIdx >= 0)
			{
				ik.twoBoneChains.erase(ik.twoBoneChains.begin() + removeIdx);
				changed = true;
			}
		}

		if (ImGui::CollapsingHeader("Look-At IK"))
		{
			auto& la = ik.lookAt;
			if (UI::BeginPropertyTable("LookAtIKTable"))
			{
				UI::PropertyLabel("Enabled");
				if (ImGui::Checkbox("##LookAtEnabled", &la.enabled)) changed = true;

				drawBoneField("Bone", "##LookAtBone", la.boneName);

				drawEntityTargetField("Target Entity", "##LookAtTargetEntity", la.targetEntityUUID);

				UI::PropertyLabel("Target Pos");
				if (ImGui::DragFloat3("##LookAtTarget", &la.targetPosition.x, 0.05f)) changed = true;

				UI::PropertyLabel("Forward Axis");
				if (ImGui::DragFloat3("##LookAtFwd", &la.forwardAxis.x, 0.05f, -1.0f, 1.0f, "%.2f")) changed = true;

				UI::PropertyLabel("Max Angle");
				if (ImGui::SliderFloat("##LookAtMaxAngle", &la.maxAngleDeg, 0.0f, 179.0f, "%.1f deg")) changed = true;

				UI::PropertyLabel("Max Distance");
				if (ImGui::DragFloat("##LookAtMaxDist", &la.maxDistance, 0.1f, 0.0f, 100.0f, "%.1f")) changed = true;
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("0 = unlimited");

				UI::PropertyLabel("Smooth Speed");
				if (ImGui::DragFloat("##LookAtSmooth", &la.smoothSpeed, 0.5f, 0.0f, 50.0f, "%.1f")) changed = true;

				UI::PropertyLabel("Weight");
				if (ImGui::SliderFloat("##LookAtWeight", &la.weight, 0.0f, 1.0f, "%.2f")) changed = true;

				UI::EndPropertyTable();
			}
		}

		if (changed)
		{
			if (Scene* s = InspectorContext::GetScene())
				s->SetDirty(true);
		}
	});

	UI::DrawComponent<BoneAttachmentComponent>("Bone Attachment", registry, selectedEntity, [&registry, selectedEntity](BoneAttachmentComponent& attach)
	{
		bool changed = false;
		Scene* curScene = InspectorContext::GetScene();
		Ref<SkeletonAsset> targetSkelAsset;
		if (curScene && attach.targetEntityUUID != 0)
		{
			entt::entity targetEnt = curScene->GetEntityByUUID(EntityUUID(attach.targetEntityUUID));
			if (targetEnt != entt::null && registry.valid(targetEnt))
			{
				if (auto* targetSkel = registry.try_get<SkeletonComponent>(targetEnt))
					targetSkelAsset = targetSkel->GetSkeleton();
			}
		}

		if (UI::BeginPropertyTable("BoneAttachmentTable"))
		{
			UI::PropertyLabel("Enabled");
			if (ImGui::Checkbox("##AttachEnabled", &attach.enabled)) changed = true;

			UI::PropertyLabel("Target Entity");
			std::string preview = "<None>";
			if (curScene && attach.targetEntityUUID != 0)
			{
				entt::entity e = curScene->GetEntityByUUID(EntityUUID(attach.targetEntityUUID));
				if (e != entt::null && registry.valid(e))
				{
					if (auto* tag = registry.try_get<TagComponent>(e))
						preview = tag->tag;
					else
						preview = std::to_string(attach.targetEntityUUID);
				}
			}
			if (ImGui::BeginCombo("##AttachTargetEntity", preview.c_str()))
			{
				if (ImGui::Selectable("<None>", attach.targetEntityUUID == 0))
				{
					attach.targetEntityUUID = 0;
					changed = true;
				}
				auto view = registry.view<UUIDComponent>();
				for (auto e : view)
				{
					uint64_t uuid = static_cast<uint64_t>(view.get<UUIDComponent>(e).uuid);
					std::string name = std::to_string(uuid);
					if (auto* tag = registry.try_get<TagComponent>(e))
						name = tag->tag;
					bool selected = (attach.targetEntityUUID == uuid);
					ImGui::PushID(static_cast<int>(uuid & 0x7FFFFFFF));
					if (ImGui::Selectable(name.c_str(), selected))
					{
						attach.targetEntityUUID = uuid;
						changed = true;
					}
					if (selected)
						ImGui::SetItemDefaultFocus();
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
				{
					if (payload->DataSize == sizeof(entt::entity))
					{
						entt::entity dropped = *static_cast<const entt::entity*>(payload->Data);
						if (registry.valid(dropped))
						{
							if (auto* u = registry.try_get<UUIDComponent>(dropped))
							{
								attach.targetEntityUUID = static_cast<uint64_t>(u->uuid);
								changed = true;
							}
						}
					}
				}
				ImGui::EndDragDropTarget();
			}
			if (attach.targetEntityUUID != 0)
			{
				ImGui::SameLine();
				if (ImGui::SmallButton("X##AttachTargetClear"))
				{
					attach.targetEntityUUID = 0;
					changed = true;
				}
			}

			UI::PropertyLabel("Bone");
			if (targetSkelAsset && targetSkelAsset->IsValid())
			{
				const char* bonePreview = attach.boneName.empty() ? "<None>" : attach.boneName.c_str();
				if (ImGui::BeginCombo("##AttachBone", bonePreview))
				{
					if (ImGui::Selectable("<None>", attach.boneName.empty()))
					{
						attach.boneName.clear();
						changed = true;
					}
					uint32_t count = targetSkelAsset->GetBoneCount();
					for (uint32_t i = 0; i < count; ++i)
					{
						const std::string& bName = targetSkelAsset->GetBoneName(i);
						bool selected = (attach.boneName == bName);
						if (ImGui::Selectable(bName.c_str(), selected))
						{
							attach.boneName = bName;
							changed = true;
						}
						if (selected)
							ImGui::SetItemDefaultFocus();
					}
					ImGui::EndCombo();
				}
			}
			else
			{
				char buf[128] = {};
				std::snprintf(buf, sizeof(buf), "%s", attach.boneName.c_str());
				if (ImGui::InputText("##AttachBone", buf, sizeof(buf)))
				{
					attach.boneName = buf;
					changed = true;
				}
			}

			UI::PropertyLabel("Inherit Scale");
			if (ImGui::Checkbox("##AttachInheritScale", &attach.inheritScale)) changed = true;

			UI::EndPropertyTable();
		}

		if (ImGui::Button("Snap to Bone"))
		{
			if (auto* tc = registry.try_get<TransformComponent>(selectedEntity))
			{
				tc->ResetPosition();
				tc->ResetRotation();
				changed = true;
			}
		}

		if (changed)
		{
			if (Scene* s = InspectorContext::GetScene())
				s->SetDirty(true);
		}
	});

	UI::DrawComponent<MeshRendererComponent>("Mesh Renderer", registry, selectedEntity, [](MeshRendererComponent& meshRenderer)
	{
		if (UI::BeginPropertyTable("MeshRendererTable"))
		{
			UI::PropertyLabel("Cast Shadows");
			bool isCastShadow = meshRenderer.IsCastShadow();
			if (ImGui::Checkbox("##CastShadow", &isCastShadow))
			{
				meshRenderer.SetCastShadow(isCastShadow);
				if (Scene* scene = InspectorContext::GetScene())
					scene->SetDirty(true);
			}

			UI::PropertyLabel("Enable Auto LOD");
			bool autoLOD = meshRenderer.IsAutoLODEnabled();
			if (ImGui::Checkbox("##EnableAutoLOD", &autoLOD))
			{
				meshRenderer.SetAutoLODEnabled(autoLOD);
				if (Scene* scene = InspectorContext::GetScene())
					scene->SetDirty(true);
			}

			UI::PropertyLabel("Octahedral Impostor");
			bool useImpostor = meshRenderer.impostorDistance > 0.0f;
			bool impostorChanged = ImGui::Checkbox("##MeshImpostor", &useImpostor);
			if (impostorChanged)
				meshRenderer.impostorDistance = useImpostor ? 65.0f : 0.0f;
			if (useImpostor)
			{
				UI::PropertyLabel("Impostor Start");
				impostorChanged |= ImGui::DragFloat("##MeshImpostorStart", &meshRenderer.impostorDistance,
					0.5f, 1.0f, 2500.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
				UI::PropertyLabel("Quality");
				impostorChanged |= ImGui::Combo("##ImpostorQuality", &meshRenderer.impostorQuality, "Low\0Medium\0High\0Ultra\0");
				UI::PropertyLabel("Parallax Correction");
				impostorChanged |= ImGui::Checkbox("##impostorParallax", &meshRenderer.impostorParallax);
				UI::PropertyLabel("Per-Pixel Depth");
				impostorChanged |= ImGui::Checkbox("##impostorPixelDepth", &meshRenderer.impostorPixelDepth);
				const auto& preset = rv::Impostors::presets[meshRenderer.impostorQuality];
				UI::PropertyLabel("Atlas");
				ImGui::Text("%d px / %d views", preset.side, preset.grid * preset.grid);
				UI::PropertyLabel("Estimated VRAM");
				ImGui::Text("%d MiB / %d MiB", preset.mib, rv::Impostors::budgetMiB);
			}
			if (impostorChanged)
				if (Scene* scene = InspectorContext::GetScene()) scene->SetDirty(true);

			if (meshRenderer.IsAutoLODEnabled())
			{
				UI::PropertyLabel("LOD Bias");
				float bias = meshRenderer.GetLODBias();
				if (ImGui::SliderFloat("##LODBias", &bias, 0.1f, 5.0f, "%.2f"))
				{
					meshRenderer.SetLODBias(bias);
					if (Scene* scene = InspectorContext::GetScene())
						scene->SetDirty(true);
				}
			}

			if (meshRenderer.gpuMesh && !meshRenderer.gpuMesh->lods.empty())
			{
				size_t lodCount = meshRenderer.gpuMesh->lods.size();
				UI::PropertyLabel("LOD Levels");
				ImGui::Text("%zu level%s", lodCount, lodCount > 1 ? "s" : "");

				UI::PropertyLabel("Active LOD");
				uint32_t cur = meshRenderer.GetCurrentLOD();
				const ImVec4 lodColors[] = {
					ImVec4(0.1f, 0.95f, 0.1f, 1.0f),
					ImVec4(0.1f, 0.75f, 1.0f, 1.0f),
					ImVec4(1.0f, 0.85f, 0.1f, 1.0f),
					ImVec4(1.0f, 0.2f,  0.2f, 1.0f)
				};
				ImVec4 color = (cur < 4) ? lodColors[cur] : lodColors[3];
				uint32_t triCount = (cur < lodCount) ? (meshRenderer.gpuMesh->lods[cur].indexCount / 3) : (meshRenderer.indexCount / 3);
				ImGui::TextColored(color, "LOD %u  (%u tris)", cur, triCount);
			}

			UI::EndPropertyTable();
		}
	});

	UI::DrawComponent<SkeletalMeshRendererComponent>("Skeletal Mesh Renderer", registry, selectedEntity, [](SkeletalMeshRendererComponent& skeletalMeshRenderer)
	{
		if (UI::BeginPropertyTable("SkeletalMeshRendererTable"))
		{
			UI::PropertyLabel("Cast Shadows");
			bool isCastShadow = skeletalMeshRenderer.IsCastShadow();
			if (ImGui::Checkbox("##CastShadow", &isCastShadow))
			{
				skeletalMeshRenderer.SetCastShadow(isCastShadow);
				if (Scene* scene = InspectorContext::GetScene())
					scene->SetDirty(true);
			}

			UI::EndPropertyTable();
		}
	});

	UI::DrawComponent<VisibilityRangeComponent>("Visibility Range", registry, selectedEntity, [](VisibilityRangeComponent& visRange)
	{
		if (UI::BeginPropertyTable("VisibilityRangeTable"))
		{
			bool changed = false;

			UI::PropertyLabel("Begin");
			if (ImGui::DragFloat("##VisBegin", &visRange.begin, 0.1f, 0.0f, 10000.0f, "%.2f m"))
			{
				if (visRange.begin < 0.0f) visRange.begin = 0.0f;
				changed = true;
			}

			UI::PropertyLabel("Begin Margin");
			if (ImGui::DragFloat("##VisBeginMargin", &visRange.beginMargin, 0.1f, 0.0f, 1000.0f, "%.2f m"))
			{
				if (visRange.beginMargin < 0.0f) visRange.beginMargin = 0.0f;
				changed = true;
			}

			UI::PropertyLabel("End");
			if (ImGui::DragFloat("##VisEnd", &visRange.end, 0.1f, 0.0f, 10000.0f, "%.2f m"))
			{
				if (visRange.end < 0.0f) visRange.end = 0.0f;
				changed = true;
			}

			UI::PropertyLabel("End Margin");
			if (ImGui::DragFloat("##VisEndMargin", &visRange.endMargin, 0.1f, 0.0f, 1000.0f, "%.2f m"))
			{
				if (visRange.endMargin < 0.0f) visRange.endMargin = 0.0f;
				changed = true;
			}

			UI::PropertyLabel("Fade");
			if (ImGui::Checkbox("##VisFade", &visRange.fade))
			{
				changed = true;
			}

			if (changed)
			{
				if (Scene* scene = InspectorContext::GetScene())
					scene->SetDirty(true);
			}

			UI::EndPropertyTable();
		}
	});
}

} // namespace rv
