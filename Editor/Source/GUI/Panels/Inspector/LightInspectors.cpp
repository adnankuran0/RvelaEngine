#include "editorpch.h"
#include "Core/ProjectManager.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/PointLightComponent.h"
#include "Scene/Components/DirectionalLightComponent.h"
#include "Scene/Components/SpotLightComponent.h"
#include "LightInspectors.h"
#include "InspectorUIUtils.h"
#include "ImGui/imgui.h"
#include "Scene/Entity.h"
#include "Scene/Components/ReflectionProbeComponent.h"
#include "Renderer/ReflectionProbeManager.h"
#include <glm/gtc/type_ptr.hpp>

namespace rv {

void LightInspectors::Draw(Scene& scene, entt::entity selectedEntity)
{
	entt::registry& registry = scene.GetRegistry();

	UI::DrawComponent<CameraComponent>("Camera", registry, selectedEntity, [](CameraComponent& camComp)
	{
		if (UI::BeginPropertyTable("CameraTable"))
		{
			auto& camera = camComp.camera;

			UI::PropertyLabel("Active");
			ImGui::Checkbox("##IsActive", &camComp.isActive);

			UI::PropertyLabel("Projection");
			const char* projectionTypes[] = { "Perspective", "Orthographic" };
			int currentProj = static_cast<int>(camera.ProjectionType);
			if (ImGui::Combo("##Projection", &currentProj, projectionTypes, 2))
				camera.ProjectionType = static_cast<Camera::Projection>(currentProj);

			if (camera.ProjectionType == Camera::Projection::Perspective)
			{
				UI::PropertyLabel("Field of View");
				ImGui::SliderFloat("##FOV", &camera.FOV, 1.0f, 120.0f, "%.1f deg");
			}
			else
			{
				UI::PropertyLabel("Ortho Size");
				ImGui::SliderFloat("##OrthoSize", &camera.OrthoSize, 0.1f, 100.0f, "%.2f");
			}

			UI::PropertyLabel("Near Clip");
			ImGui::SliderFloat("##NearClip", &camera.NearClip, 0.001f, 10.0f, "%.3f");

			UI::PropertyLabel("Far Clip");
			ImGui::SliderFloat("##FarClip", &camera.FarClip, 1.0f, 5000.0f, "%.1f");

			UI::EndPropertyTable();
		}
	});

	UI::DrawComponent<PointLightComponent>("Point Light", registry, selectedEntity, [](PointLightComponent& pointLight)
	{
		if (UI::BeginPropertyTable("PointLightTable"))
		{
			UI::PropertyLabel("Color");
			float color[3] = { pointLight.color.r, pointLight.color.g, pointLight.color.b };
			if (ImGui::ColorEdit3("##LightColor", color, ImGuiColorEditFlags_NoInputs))
				pointLight.color = glm::vec3(color[0], color[1], color[2]);

			UI::PropertyLabel("Intensity");
			ImGui::DragFloat("##Intensity", &pointLight.intensity, 0.1f, 0.0f, 100.0f, "%.2f");

			UI::PropertyLabel("Radius");
			if (ImGui::SliderFloat("##Radius", &pointLight.radius, 0.1f, 50.0f, "%.2f"))
				pointLight.shadowDirty = true;

			UI::PropertyLabel("Falloff");
			ImGui::SliderFloat("##Falloff", &pointLight.falloff, 0.0f, 10.0f, "%.2f");

			UI::PropertyLabel("Cast Shadows");
			if (ImGui::Checkbox("##CastShadows", &pointLight.castShadows))
				pointLight.shadowDirty = true;

			if (pointLight.castShadows)
			{
				UI::PropertyLabel("Static Shadow");
				if (ImGui::Checkbox("##StaticShadow", &pointLight.staticShadow))
					pointLight.shadowDirty = true;

				if (pointLight.staticShadow)
				{
					UI::PropertyLabel("Update Shadow");
					if (ImGui::Button("Bake##PointShadow"))
						pointLight.shadowDirty = true;
				}

				UI::PropertyLabel("Shadow Bias");
				if (ImGui::SliderFloat("##ShadowBias", &pointLight.shadowBias, 0.0f, 0.1f, "%.4f"))
					pointLight.shadowDirty = true;

				UI::PropertyLabel("Blur Radius");
				ImGui::SliderFloat("##BlurRadius", &pointLight.blurRadius, 0.0f, 0.1f, "%.4f");

				UI::PropertyLabel("Reverse Cull Face");
				if (ImGui::Checkbox("##ReverseCullFace", &pointLight.reverseCullFace))
					pointLight.shadowDirty = true;
			}

			UI::PropertyLabel("Lens Flare");
			ImGui::Checkbox("##PointLensFlare", &pointLight.lensFlare);
			if (pointLight.lensFlare)
			{
				UI::PropertyLabel("Flare Intensity");
				ImGui::SliderFloat("##PointFlareIntensity", &pointLight.lensFlareIntensity, 0.0f, 5.0f, "%.2f");
				UI::PropertyLabel("Flare Scale");
				ImGui::SliderFloat("##PointFlareScale", &pointLight.lensFlareScale, 0.1f, 3.0f, "%.2f");
			}

			UI::EndPropertyTable();
		}
	});

	UI::DrawComponent<DirectionalLightComponent>("Directional Light", registry, selectedEntity, [](DirectionalLightComponent& dirLight)
	{
		if (UI::BeginPropertyTable("DirLightTable"))
		{
			UI::PropertyLabel("Color");
			float color[3] = { dirLight.color.r, dirLight.color.g, dirLight.color.b };
			if (ImGui::ColorEdit3("##DirLightColor", color, ImGuiColorEditFlags_NoInputs))
				dirLight.color = glm::vec3(color[0], color[1], color[2]);

			UI::PropertyLabel("Intensity");
			ImGui::DragFloat("##DirIntensity", &dirLight.intensity, 0.05f, 0.0f, 50.0f, "%.2f");

			UI::PropertyLabel("Cast Shadows");
			if (ImGui::Checkbox("##DirCastShadows", &dirLight.castShadows))
				dirLight.shadowDirty = true;

			if (dirLight.castShadows)
			{
				UI::PropertyLabel("Static Shadow");
				if (ImGui::Checkbox("##DirStaticShadow", &dirLight.staticShadow))
					dirLight.shadowDirty = true;

				if (dirLight.staticShadow)
				{
					UI::PropertyLabel("Update Shadow");
					if (ImGui::Button("Bake##DirShadow"))
						dirLight.shadowDirty = true;
				}

				UI::PropertyLabel("Shadow Bias");
				if (ImGui::SliderFloat("##DirShadowBias", &dirLight.shadowBias, 0.0f, 0.02f, "%.4f"))
					dirLight.shadowDirty = true;

				UI::PropertyLabel("Normal Bias");
				if (ImGui::SliderFloat("##DirNormalBias", &dirLight.normalBias, 0.0f, 0.05f, "%.4f"))
					dirLight.shadowDirty = true;

				const auto project = ProjectManager::GetActiveProject();
				const bool pcss = project && project->GetSettings().shadowFilterMode == ShadowFilterMode::PCSS;
				UI::PropertyLabel(pcss ? "Angular Radius" : "Blur Radius");
				ImGui::SliderFloat("##DirBlurRadius", &dirLight.blurRadius, 0.0f, 3.0f, pcss ? "%.2f deg" : "%.3f");

				if (!dirLight.staticShadow)
				{
					UI::PropertyLabel("Shadow Distance");
					if (ImGui::DragFloat("##DirShadowDistance", &dirLight.shadowDistance, 1.0f, 10.0f, 1000.0f, "%.1f m"))
						dirLight.shadowDirty = true;

					UI::PropertyLabel("Cascade Split Lambda");
					if (ImGui::SliderFloat("##DirCascadeLambda", &dirLight.cascadeLambda, 0.0f, 1.0f, "%.2f"))
						dirLight.shadowDirty = true;
				}

				UI::PropertyLabel("Reverse Cull Face");
				if (ImGui::Checkbox("##DirReverseCullFace", &dirLight.reverseCullFace))
					dirLight.shadowDirty = true;

				UI::PropertyLabel("Contact Shadows");
				ImGui::Checkbox("##DirContactShadows", &dirLight.contactShadows);
			}

			UI::PropertyLabel("Lens Flare");
			ImGui::Checkbox("##DirLensFlare", &dirLight.lensFlare);
			if (dirLight.lensFlare)
			{
				UI::PropertyLabel("Flare Intensity");
				ImGui::SliderFloat("##DirFlareIntensity", &dirLight.lensFlareIntensity, 0.0f, 5.0f, "%.2f");
				UI::PropertyLabel("Flare Scale");
				ImGui::SliderFloat("##DirFlareScale", &dirLight.lensFlareScale, 0.1f, 3.0f, "%.2f");
			}

			UI::EndPropertyTable();
		}
	});

	UI::DrawComponent<SpotLightComponent>("Spot Light", registry, selectedEntity, [](SpotLightComponent& spotLight)
	{
		if (UI::BeginPropertyTable("SpotLightTable"))
		{
			UI::PropertyLabel("Color");
			float color[3] = { spotLight.color.r, spotLight.color.g, spotLight.color.b };
			if (ImGui::ColorEdit3("##SpotLightColor", color, ImGuiColorEditFlags_NoInputs))
				spotLight.color = glm::vec3(color[0], color[1], color[2]);

			UI::PropertyLabel("Intensity");
			ImGui::DragFloat("##SpotIntensity", &spotLight.intensity, 0.1f, 0.0f, 100.0f, "%.2f");

			UI::PropertyLabel("Radius");
			if (ImGui::SliderFloat("##SpotRadius", &spotLight.radius, 0.1f, 100.0f, "%.2f"))
				spotLight.shadowDirty = true;

			UI::PropertyLabel("Inner Angle");
			if (ImGui::SliderFloat("##InnerAngle", &spotLight.innerAngle, 0.1f, 89.0f, "%.1f deg"))
			{
				if (spotLight.innerAngle > spotLight.outerAngle)
					spotLight.outerAngle = spotLight.innerAngle;
				spotLight.UpdateCutoffs();
				spotLight.shadowDirty = true;
			}

			UI::PropertyLabel("Outer Angle");
			if (ImGui::SliderFloat("##OuterAngle", &spotLight.outerAngle, 0.1f, 89.0f, "%.1f deg"))
			{
				if (spotLight.outerAngle < spotLight.innerAngle)
					spotLight.innerAngle = spotLight.outerAngle;
				spotLight.UpdateCutoffs();
				spotLight.shadowDirty = true;
			}

			UI::PropertyLabel("Cast Shadows");
			if (ImGui::Checkbox("##SpotCastShadows", &spotLight.castShadows))
				spotLight.shadowDirty = true;

			if (spotLight.castShadows)
			{
				UI::PropertyLabel("Static Shadow");
				if (ImGui::Checkbox("##SpotStaticShadow", &spotLight.staticShadow))
					spotLight.shadowDirty = true;

				if (spotLight.staticShadow)
				{
					UI::PropertyLabel("Update Shadow");
					if (ImGui::Button("Bake##SpotShadow"))
						spotLight.shadowDirty = true;
				}

				UI::PropertyLabel("Shadow Bias");
				if (ImGui::SliderFloat("##SpotShadowBias", &spotLight.shadowBias, 0.0f, 0.05f, "%.4f"))
					spotLight.shadowDirty = true;

				UI::PropertyLabel("Blur Radius");
				ImGui::SliderFloat("##SpotBlurRadius", &spotLight.blurRadius, 0.0f, 3.0f, "%.3f");

				UI::PropertyLabel("Reverse Cull Face");
				if (ImGui::Checkbox("##SpotReverseCullFace", &spotLight.reverseCullFace))
					spotLight.shadowDirty = true;
			}

			UI::PropertyLabel("Lens Flare");
			ImGui::Checkbox("##SpotLensFlare", &spotLight.lensFlare);
			if (spotLight.lensFlare)
			{
				UI::PropertyLabel("Flare Intensity");
				ImGui::SliderFloat("##SpotFlareIntensity", &spotLight.lensFlareIntensity, 0.0f, 5.0f, "%.2f");
				UI::PropertyLabel("Flare Scale");
				ImGui::SliderFloat("##SpotFlareScale", &spotLight.lensFlareScale, 0.1f, 3.0f, "%.2f");
			}

			UI::EndPropertyTable();
		}
	});

	UI::DrawComponent<ReflectionProbeComponent>("Reflection Probe", registry, selectedEntity, [&](ReflectionProbeComponent& probe)
	{
		if (UI::BeginPropertyTable("ReflectionProbeTable"))
		{
			UI::PropertyLabel("Extents");
			if (ImGui::DragFloat3("##Extents", glm::value_ptr(probe.extents), 0.1f, 0.1f, 1000.0f))
				probe.isDirty = true;

			UI::PropertyLabel("Origin Offset");
			if (ImGui::DragFloat3("##OriginOffset", glm::value_ptr(probe.originOffset), 0.05f))
				probe.isDirty = true;

			UI::PropertyLabel("Box Projection");
			ImGui::Checkbox("##BoxProjection", &probe.boxProjection);

			UI::PropertyLabel("Interior");
			if (ImGui::Checkbox("##Interior", &probe.interior))
				probe.isDirty = true;

			UI::PropertyLabel("Blend Distance");
			ImGui::SliderFloat("##BlendDistance", &probe.blendDistance, 0.0f, 10.0f, "%.2f");

			UI::PropertyLabel("Intensity");
			ImGui::SliderFloat("##Intensity", &probe.intensity, 0.0f, 5.0f, "%.2f");

			UI::PropertyLabel("Priority");
			ImGui::DragInt("##Priority", &probe.priority, 1, 0, 100);

			UI::PropertyLabel("Resolution");
			const char* resOptions[] = { "128", "256", "512" };
			int currentResIdx = (probe.resolution == 128) ? 0 : ((probe.resolution == 512) ? 2 : 1);
			if (ImGui::Combo("##Resolution", &currentResIdx, resOptions, 3))
			{
				probe.resolution = (currentResIdx == 0) ? 128 : ((currentResIdx == 2) ? 512 : 256);
				probe.isDirty = true;
			}

			UI::EndPropertyTable();
		}

		ImGui::Spacing();
		if (ImGui::Button("Bake Probe", ImVec2(-1, 28)))
		{
			probe.isDirty = true;
			ReflectionProbeManager::Get().BakeProbe(scene, selectedEntity, probe);
		}
	});
}

} // namespace rv
