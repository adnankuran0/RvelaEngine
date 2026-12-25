#include "editorpch.h"
#include "Asset/AssetMeta.h"
#include "Scene/Components/AudioEmitterComponent.h"
#include "Scene/Components/ParticleEmitterComponent.h"
#include "Scene/Components/AnimatorComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/DecalComponent.h"
#include "MediaInspectors.h"
#include "InspectorUIUtils.h"
#include "InspectorContext.h"
#include "ImGui/imgui.h"
#include "EditorUtils.h"
#include "Audio/AudioManager.h"
#include "Audio/AudioSystem.h"
#include "GUI/AudioEffectUI.h"
#include "Scene/Entity.h"
#include "Scene/Systems/ParticleSystem.h"
#include "Animation/AnimationRetargeter.h"
#include "Asset/AssetManager.h"
#include "AssetImporters/AnimationLibrarySerializer.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace rv {

void MediaInspectors::Draw(Scene& scene, entt::entity selectedEntity)
{
	entt::registry& registry = scene.GetRegistry();

	UI::DrawComponent<AudioEmitterComponent>("Audio Emitter", registry, selectedEntity, [](AudioEmitterComponent& emitter)
	{
		auto& audio = AudioManager::Get();

		std::string audioName = EditorUtils::GetAssetFileName(emitter.audioClipUUID);
		UI::DrawFullWidthAssetDropSlot("Audio Clip", audioName, [&](const std::string& pathStr)
		{
			if (pathStr.ends_with(".wav") || pathStr.ends_with(".mp3"))
			{
				AssetUUID audioClipUUID = EditorUtils::ReadUUIDFromMeta(pathStr);
				emitter.audioClipUUID = audioClipUUID;
			}
		});

		ImGui::Spacing();

		if (UI::BeginPropertyTable("AudioClipTable"))
		{
			auto& busses = audio.GetBusses();
			AudioBus* currentBus = audio.GetBus(emitter.busID);
			if (!currentBus)
			{
				emitter.busID = 0;
				audio.SetBus(emitter.instanceID, 0);
				currentBus = audio.GetBus(emitter.busID);
			}

			std::string currentBusName = currentBus ? currentBus->GetName() : "Master";
			for (const auto& bus : busses)
			{
				if (bus->GetID() == emitter.busID)
				{
					currentBusName = bus->GetName();
					break;
				}
			}

			UI::PropertyLabel("Output Bus");
			if (ImGui::BeginCombo("##OutputBus", currentBusName.c_str()))
			{
				for (const auto& bus : busses)
				{
					bool isSelected = (emitter.busID == bus->GetID());
					if (ImGui::Selectable(bus->GetName().c_str(), isSelected))
					{
						emitter.busID = bus->GetID();
						audio.SetBus(emitter.instanceID, bus->GetID());
					}
					if (isSelected)
						ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}

			UI::PropertyLabel("Playback");
			float playbackBtnWidth = (ImGui::GetContentRegionAvail().x - (2.0f * 4.0f)) / 3.0f;
			if (ImGui::Button("Play", ImVec2(playbackBtnWidth, 22))) AudioSystem::PlayEmitter(emitter);
			ImGui::SameLine(0, 4.0f);
			if (ImGui::Button("Pause", ImVec2(playbackBtnWidth, 22))) audio.Pause(emitter.instanceID);
			ImGui::SameLine(0, 4.0f);
			if (ImGui::Button("Stop", ImVec2(playbackBtnWidth, 22))) audio.Stop(emitter.instanceID);

			UI::PropertyLabel("Volume");
			float volume = emitter.volume;
			if (ImGui::SliderFloat("##Volume", &volume, 0.0f, 2.0f, "%.2f"))
			{
				emitter.volume = volume;
				audio.SetVolume(emitter.instanceID, volume);
			}

			UI::PropertyLabel("Pitch");
			float pitch = emitter.pitch;
			if (ImGui::SliderFloat("##Pitch", &pitch, 0.01f, 4.0f, "%.2f"))
			{
				emitter.pitch = pitch;
				audio.SetPitch(emitter.instanceID, pitch);
			}

			UI::PropertyLabel("Loop");
			bool loop = emitter.loop;
			if (ImGui::Checkbox("##Loop", &loop))
			{
				emitter.loop = loop;
				audio.SetLoop(emitter.instanceID, loop);
			}

			UI::PropertyLabel("Play On Create");
			ImGui::Checkbox("##PlayOnCreate", &emitter.playOnCreate);

			UI::PropertyLabel("Spatial Audio");
			bool spatial = emitter.spatial;
			if (ImGui::Checkbox("##Spatial", &spatial))
			{
				emitter.spatial = spatial;
				audio.SetSpatial(emitter.instanceID, spatial);
			}

			UI::EndPropertyTable();
		}

		if (emitter.spatial)
		{
			if (ImGui::CollapsingHeader("Attenuation"))
			{
				if (UI::BeginPropertyTable("AttenuationTable"))
				{
					UI::PropertyLabel("Distance Model");
					const char* attenuationModels[] = { "None", "Inverse", "Linear", "Exponential" };
					int currentModel = static_cast<int>(emitter.attenuationModel);
					if (ImGui::Combo("##AttModel", &currentModel, attenuationModels, 4))
					{
						emitter.attenuationModel = static_cast<AttenuationModel>(currentModel);
						audio.SetAttenuationModel(emitter.instanceID, emitter.attenuationModel);
					}

					if (emitter.attenuationModel != AttenuationModel::None)
					{
						UI::PropertyLabel("Min Distance");
						float minDist = emitter.minDistance;
						if (ImGui::DragFloat("##MinDist", &minDist, 0.1f, 0.01f, emitter.maxDistance - 0.01f, "%.2f"))
						{
							emitter.minDistance = minDist;
							audio.SetMinDistance(emitter.instanceID, minDist);
						}

						UI::PropertyLabel("Max Distance");
						float maxDist = emitter.maxDistance;
						if (ImGui::DragFloat("##MaxDist", &maxDist, 0.5f, emitter.minDistance + 0.01f, 10000.0f, "%.2f"))
						{
							emitter.maxDistance = maxDist;
							audio.SetMaxDistance(emitter.instanceID, maxDist);
						}

						if (emitter.attenuationModel == AttenuationModel::Inverse || emitter.attenuationModel == AttenuationModel::Exponential)
						{
							UI::PropertyLabel("Rolloff");
							float rolloff = emitter.rolloff;
							if (ImGui::SliderFloat("##Rolloff", &rolloff, 0.0f, 10.0f, "%.2f"))
							{
								emitter.rolloff = rolloff;
								audio.SetRolloff(emitter.instanceID, rolloff);
							}
						}
					}
					UI::EndPropertyTable();
				}
			}

			if (ImGui::CollapsingHeader("Doppler Effect"))
			{
				if (UI::BeginPropertyTable("DopplerTable"))
				{
					UI::PropertyLabel("Enabled");
					bool dopplerEnabled = emitter.doppler;
					if (ImGui::Checkbox("##DopplerEnabled", &dopplerEnabled))
					{
						emitter.doppler = dopplerEnabled;
						audio.SetDopplerFactor(emitter.instanceID, dopplerEnabled ? emitter.dopplerFactor : 0.0f);
					}

					if (emitter.doppler)
					{
						UI::PropertyLabel("Factor");
						float dopplerFactor = emitter.dopplerFactor;
						if (ImGui::SliderFloat("##DopplerFactor", &dopplerFactor, 0.0f, 5.0f, "%.2f"))
						{
							emitter.dopplerFactor = dopplerFactor;
							audio.SetDopplerFactor(emitter.instanceID, dopplerFactor);
						}
					}
					UI::EndPropertyTable();
				}
			}
		}

		if (ImGui::CollapsingHeader("Audio Effects"))
		{
			UI::DrawAudioEffectsList("EmitterFX", emitter.effects,
				[&](std::shared_ptr<AudioEffect> fx) {
					emitter.AddEffect(fx);
					audio.AddEmitterEffect(emitter.instanceID, fx);
				},
				[&](size_t index) {
					emitter.RemoveEffect(index);
					audio.RemoveEmitterEffect(emitter.instanceID, index);
				}
			);
		}
	});

	UI::DrawComponent<ParticleEmitterComponent>("Particle Emitter", registry, selectedEntity, [&](ParticleEmitterComponent& emitter)
	{
		if (UI::BeginPropertyTable("ParticleEmitterGeneralTable"))
		{
			UI::PropertyLabel("Emitting");
			bool emitting = emitter.emitting;
			if (ImGui::Checkbox("##Emitting", &emitting))
			{
				if (emitting)
				{
					if (emitter.oneShot && emitter.isFinished)
						scene.GetParticleSystem().ResetEmitter(selectedEntity);
					else
						emitter.emitting = true;
				}
				else
				{
					emitter.emitting = false;
				}
			}

			UI::PropertyLabel("Amount");
			int amount = static_cast<int>(emitter.amount);
			if (ImGui::DragInt("##Amount", &amount, 1.0f, 1, 100000))
				emitter.amount = static_cast<uint32_t>(std::max(1, amount));

			UI::PropertyLabel("Local Coords");
			ImGui::Checkbox("##LocalCoords", &emitter.localCoords);

			UI::EndPropertyTable();
		}

		ImGui::Spacing();

		if (ImGui::CollapsingHeader("Time##ParticleTime"))
		{
			if (UI::BeginPropertyTable("ParticleTimeTable"))
			{
				UI::PropertyLabel("Lifetime");
				ImGui::DragFloat("##Lifetime", &emitter.lifetime, 0.05f, 0.01f, 100.0f, "%.2f s");

				UI::PropertyLabel("One Shot");
				ImGui::Checkbox("##OneShot", &emitter.oneShot);

				UI::PropertyLabel("Speed Scale");
				ImGui::DragFloat("##SpeedScale", &emitter.speedScale, 0.05f, 0.0f, 20.0f, "%.2f");

				UI::PropertyLabel("Explosiveness");
				ImGui::SliderFloat("##Explosiveness", &emitter.explosiveness, 0.0f, 1.0f, "%.2f");

				UI::PropertyLabel("Randomness");
				ImGui::SliderFloat("##Randomness", &emitter.randomness, 0.0f, 1.0f, "%.2f");

				UI::PropertyLabel("Lifetime Random");
				ImGui::SliderFloat("##LifetimeRandomness", &emitter.lifetimeRandomness, 0.0f, 1.0f, "%.2f");

				UI::EndPropertyTable();
			}
		}

		if (ImGui::CollapsingHeader("Emission Shape##ParticleShape"))
		{
			if (UI::BeginPropertyTable("ParticleShapeTable"))
			{
				UI::PropertyLabel("Shape");
				const char* shapeTypes[] = { "Point", "Sphere", "Sphere Surface", "Box" };
				int currentShape = static_cast<int>(emitter.emitterShape);
				if (ImGui::Combo("##Shape", &currentShape, shapeTypes, 4))
					emitter.emitterShape = static_cast<ParticleEmitterShape>(currentShape);

				if (emitter.emitterShape != ParticleEmitterShape::Point)
				{
					UI::DrawVec3Control("Extents", emitter.shapeDimensions, 1.0f, 0.05f, 0.001f, 1000.0f);
				}

				UI::EndPropertyTable();
			}
		}

		if (ImGui::CollapsingHeader("Direction & Velocity##ParticleDir"))
		{
			if (UI::BeginPropertyTable("ParticleDirTable"))
			{
				UI::DrawVec3Control("Direction", emitter.direction, 0.0f, 0.05f);

				UI::PropertyLabel("Spread");
				ImGui::SliderFloat("##Spread", &emitter.spread, 0.0f, 180.0f, "%.1f deg");

				UI::DrawVec3Control("Gravity", emitter.gravity, 0.0f, 0.1f);

				UI::PropertyLabel("Linear Vel Min");
				ImGui::DragFloat("##LinVelMin", &emitter.linearVelocityMin, 0.1f, -1000.0f, emitter.linearVelocityMax, "%.2f");

				UI::PropertyLabel("Linear Vel Max");
				ImGui::DragFloat("##LinVelMax", &emitter.linearVelocityMax, 0.1f, emitter.linearVelocityMin, 1000.0f, "%.2f");

				UI::PropertyLabel("Angular Vel Min");
				ImGui::DragFloat("##AngVelMin", &emitter.angularVelocityMin, 0.1f, -1000.0f, emitter.angularVelocityMax, "%.2f");

				UI::PropertyLabel("Angular Vel Max");
				ImGui::DragFloat("##AngVelMax", &emitter.angularVelocityMax, 0.1f, emitter.angularVelocityMin, 1000.0f, "%.2f");

				UI::PropertyLabel("Rotation Min");
				ImGui::DragFloat("##RotationMin", &emitter.rotationMin, 0.5f, -3600.0f, emitter.rotationMax, "%.1f deg");

				UI::PropertyLabel("Rotation Max");
				ImGui::DragFloat("##RotationMax", &emitter.rotationMax, 0.5f, emitter.rotationMin, 3600.0f, "%.1f deg");

				UI::PropertyLabel("Linear Accel Min");
				ImGui::DragFloat("##LinAccelMin", &emitter.linearAccelMin, 0.1f, -1000.0f, emitter.linearAccelMax, "%.2f");

				UI::PropertyLabel("Linear Accel Max");
				ImGui::DragFloat("##LinAccelMax", &emitter.linearAccelMax, 0.1f, emitter.linearAccelMin, 1000.0f, "%.2f");

				UI::PropertyLabel("Damping Min");
				ImGui::DragFloat("##DampingMin", &emitter.dampingMin, 0.01f, 0.0f, emitter.dampingMax, "%.2f");

				UI::PropertyLabel("Damping Max");
				ImGui::DragFloat("##DampingMax", &emitter.dampingMax, 0.01f, emitter.dampingMin, 1000.0f, "%.2f");

				UI::EndPropertyTable();
			}
		}

		if (ImGui::CollapsingHeader("Scale & Color##ParticleVisuals"))
		{
			if (UI::BeginPropertyTable("ParticleVisualsTable"))
			{
				UI::PropertyLabel("Scale Min");
				ImGui::DragFloat("##ScaleMin", &emitter.scaleMin, 0.05f, 0.0f, emitter.scaleMax, "%.2f");

				UI::PropertyLabel("Scale Max");
				ImGui::DragFloat("##ScaleMax", &emitter.scaleMax, 0.05f, emitter.scaleMin, 100.0f, "%.2f");

				UI::PropertyLabel("Scale End");
				ImGui::DragFloat("##ScaleEnd", &emitter.scaleEnd, 0.05f, 0.0f, 100.0f, "%.2f");

				UI::PropertyLabel("Start Color");
				float startCol[4] = { emitter.startColor.r, emitter.startColor.g, emitter.startColor.b, emitter.startColor.a };
				if (ImGui::ColorEdit4("##StartColor", startCol))
					emitter.startColor = glm::vec4(startCol[0], startCol[1], startCol[2], startCol[3]);

				UI::PropertyLabel("End Color");
				float endCol[4] = { emitter.endColor.r, emitter.endColor.g, emitter.endColor.b, emitter.endColor.a };
				if (ImGui::ColorEdit4("##EndColor", endCol))
					emitter.endColor = glm::vec4(endCol[0], endCol[1], endCol[2], endCol[3]);

				UI::EndPropertyTable();
			}
		}
	});

	UI::DrawComponent<DecalComponent>("Decal", registry, selectedEntity, [&](DecalComponent& decal)
	{
		if (UI::BeginPropertyTable("DecalTable"))
		{
			UI::PropertyLabel("Texture");
			AssetUUID texUUID = decal.textureUUID;
			if (UI::DrawTextureSlot("##DecalTexture", "None (Texture)", texUUID))
			{
				InspectorContext::ApplyEntityChange(selectedEntity, texUUID.IsValid() ? "Assign Decal Texture" : "Clear Decal Texture", [&]() {
					if (texUUID.IsValid())
						decal.SetTexture(texUUID);
					else
						decal.ClearTexture();
				});
			}

			UI::PropertyLabel("Texture Filter");
			static const char* filterNames[] = { "Default", "Nearest", "Linear", "Nearest Mipmap", "Linear Mipmap" };
			int currentFilter = static_cast<int>(decal.textureFilter);
			if (ImGui::Combo("##DecalTextureFilter", &currentFilter, filterNames, IM_ARRAYSIZE(filterNames)))
			{
				InspectorContext::ApplyEntityChange(selectedEntity, "Change Decal Texture Filter", [&]() {
					decal.textureFilter = static_cast<TextureFilter>(currentFilter);
				});
			}

			UI::PropertyLabel("Color");
			float col[4] = { decal.color.r, decal.color.g, decal.color.b, decal.color.a };
			if (ImGui::ColorEdit4("##DecalColor", col))
				decal.color = glm::vec4(col[0], col[1], col[2], col[3]);

			UI::PropertyLabel("Opacity");
			ImGui::SliderFloat("##DecalOpacity", &decal.opacity, 0.0f, 1.0f);

			UI::PropertyLabel("Lit");
			ImGui::Checkbox("##DecalLit", &decal.lit);

			if (decal.lit)
			{
				UI::PropertyLabel("Receive Shadows");
				ImGui::Checkbox("##DecalReceiveShadows", &decal.receiveShadows);

				UI::PropertyLabel("Normal Map");
				AssetUUID normalUUID = decal.normalMapUUID;
				if (UI::DrawTextureSlot("##DecalNormalMap", "None (Normal Map)", normalUUID))
				{
					InspectorContext::ApplyEntityChange(selectedEntity, normalUUID.IsValid() ? "Assign Decal Normal Map" : "Clear Decal Normal Map", [&]() {
						if (normalUUID.IsValid())
							decal.SetNormalMap(normalUUID);
						else
							decal.ClearNormalMap();
					});
				}

				if (decal.normalMapUUID.IsValid())
				{
					UI::PropertyLabel("Normal Strength");
					ImGui::SliderFloat("##DecalNormalStrength", &decal.normalStrength, 0.0f, 2.0f, "%.2f");
				}

				UI::PropertyLabel("Roughness Map");
				AssetUUID roughUUID = decal.roughnessMapUUID;
				if (UI::DrawTextureSlot("##DecalRoughnessMap", "None (Roughness Map)", roughUUID))
				{
					InspectorContext::ApplyEntityChange(selectedEntity, roughUUID.IsValid() ? "Assign Decal Roughness Map" : "Clear Decal Roughness Map", [&]() {
						if (roughUUID.IsValid())
							decal.SetRoughnessMap(roughUUID);
						else
							decal.ClearRoughnessMap();
					});
				}

				UI::PropertyLabel("Roughness");
				ImGui::SliderFloat("##DecalRoughness", &decal.roughness, 0.0f, 1.0f, "%.2f");

				UI::PropertyLabel("Metallic");
				ImGui::SliderFloat("##DecalMetallic", &decal.metallic, 0.0f, 1.0f, "%.2f");
			}

			UI::PropertyLabel("Angle Cutoff");
			ImGui::SliderFloat("##DecalAngleCutoff", &decal.angleCutoff, 0.0f, 90.0f, "%.1f deg");

			UI::PropertyLabel("Upper Fade");
			ImGui::SliderFloat("##DecalUpperFade", &decal.upperFade, 0.0f, 0.5f, "%.2f");

			UI::PropertyLabel("Lower Fade");
			ImGui::SliderFloat("##DecalLowerFade", &decal.lowerFade, 0.0f, 0.5f, "%.2f");

			UI::PropertyLabel("Distance Fade");
			ImGui::Checkbox("##DecalDistanceFade", &decal.distanceFade);

			if (decal.distanceFade)
			{
				UI::PropertyLabel("Fade Start");
				ImGui::DragFloat("##DecalFadeStart", &decal.fadeStart, 0.5f, 0.0f, decal.fadeEnd, "%.1f m");

				UI::PropertyLabel("Fade End");
				ImGui::DragFloat("##DecalFadeEnd", &decal.fadeEnd, 0.5f, decal.fadeStart, 1000.0f, "%.1f m");
			}

			UI::PropertyLabel("Render Order");
			ImGui::DragInt("##DecalRenderOrder", &decal.renderOrder, 1, -100, 100);

			UI::EndPropertyTable();
		}
	});

	UI::DrawComponent<AnimatorComponent>("Animator", registry, selectedEntity, [&](AnimatorComponent& animator)
	{
		std::string animLibName = EditorUtils::GetAssetFileName(animator.libraryUUID);
		UI::DrawFullWidthAssetDropSlot("Animation Library", animLibName, [&](const std::string& pathStr)
		{
			if (pathStr.ends_with(".ranimlib"))
			{
				AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
				if (uuid.IsValid())
				{
					animator.SetLibrary(uuid);
				}
			}
		});

		std::string animTreeName = EditorUtils::GetAssetFileName(animator.treeUUID);
		UI::DrawFullWidthAssetDropSlot("Animation Tree (.rat)", animTreeName, [&](const std::string& pathStr)
		{
			if (pathStr.ends_with(".rat"))
			{
				AssetUUID uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
				if (uuid.IsValid())
				{
					animator.SetTree(uuid);
				}
			}
		});

		if (animator.treeAsset)
		{
			if (ImGui::SmallButton("Clear Animation Tree"))
			{
				animator.SetTree(AssetUUID::Invalid());
			}
			else
			{
				ImGui::Text("Base State: %s (%.0f%%)",
					animator.GetCurrentStateName(0).c_str(),
					animator.GetStateNormalizedTime(0) * 100.0f);
				if (animator.treeAsset->GetTree().overlayLayer.enabled)
				{
					ImGui::Text("Overlay State: %s (%.0f%%)",
						animator.GetCurrentStateName(1).c_str(),
						animator.GetStateNormalizedTime(1) * 100.0f);
				}
			}
		}

		ImGui::Spacing();

		if (UI::BeginPropertyTable("AnimatorTable"))
		{
			if (animator.library && !animator.library->GetClips().empty())
			{
				UI::PropertyLabel("Active Clip");
				if (ImGui::BeginCombo("##ActiveClipCombo", animator.currentClipName.c_str()))
				{
					const auto& clips = animator.library->GetClips();

					std::vector<std::string> sortedNames;
					sortedNames.reserve(clips.size());
					for (const auto& [name, clip] : clips)
					{
						sortedNames.push_back(name);
					}
					std::sort(sortedNames.begin(), sortedNames.end());

					for (const auto& name : sortedNames)
					{
						bool isSelected = (animator.currentClipName == name);
						if (ImGui::Selectable(name.c_str(), isSelected))
						{
							animator.SetClip(name);
						}
						if (isSelected)
							ImGui::SetItemDefaultFocus();
					}
					ImGui::EndCombo();
				}
			}

			UI::PropertyLabel("Speed");
			ImGui::DragFloat("##PlaybackSpeed", &animator.playbackSpeed, 0.05f, -10.0f, 10.0f, "%.2fx");

			UI::PropertyLabel("Autoplay");
			ImGui::Checkbox("##AutoPlay", &animator.autoplay);

			UI::EndPropertyTable();
		}

		if (animator.library && registry.any_of<SkeletonComponent>(selectedEntity))
		{
			auto& skelComp = registry.get<SkeletonComponent>(selectedEntity);
			AssetUUID srcSkelUUID = animator.library->GetSourceSkeletonUUID();
			AssetUUID dstSkelUUID = skelComp.GetSkeletonID();

			if (srcSkelUUID.IsValid() && dstSkelUUID.IsValid() && srcSkelUUID != dstSkelUUID)
			{
				auto srcSkel = AssetManager::Get().GetAsset<SkeletonAsset>(srcSkelUUID);
				auto dstSkel = skelComp.GetSkeleton();

				ImGui::Spacing();
				if (srcSkel && srcSkel->IsHumanoid() && dstSkel && dstSkel->IsHumanoid())
				{
					ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.3f, 1.0f), "Retargeting: Active (Humanoid)");
					if (ImGui::Button("Bake Retargeted Library", ImVec2(-FLT_MIN, 24.0f)))
					{
						std::filesystem::path srcLibPath = EditorUtils::GetAssetSourcePath(animator.libraryUUID);
						std::filesystem::path dstSkelPath = EditorUtils::GetAssetSourcePath(dstSkelUUID);
						if (!srcLibPath.empty())
						{
							std::string suffix = dstSkelPath.empty() ? "Retargeted" : dstSkelPath.stem().string();
							std::filesystem::path outPath = srcLibPath.parent_path() /
								(srcLibPath.stem().string() + "_" + suffix + ".ranimlib");

							auto& assetReg = AssetManager::Get().GetRegistry();
							AssetMeta meta = assetReg.GetOrCreateMeta(outPath);
							meta.importerID = "AnimationLibraryLoader";

							auto bakedLib = AnimationRetargeter::BakeLibrary(
								animator.library, srcSkel, dstSkel, meta.uuid, 30.0f);

							if (bakedLib && AnimationLibrarySerializer::Save(bakedLib, outPath))
							{
								assetReg.SaveMeta(outPath, meta);
								assetReg.RegisterSubAsset(meta.uuid, outPath, "AnimationLibraryLoader");
								LOG_INFO("Baked retargeted animation library: {}", outPath.string());
							}
							else
							{
								LOG_ERROR("Failed to bake retargeted animation library: {}", outPath.string());
							}
						}
						else
						{
							LOG_ERROR("Cannot determine source path for animation library.");
						}
					}
				}
				else
				{
					ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.2f, 1.0f), "Retargeting: Inactive (Non-Humanoid Skeleton)");
				}
			}
		}
	});
}

} // namespace rv
