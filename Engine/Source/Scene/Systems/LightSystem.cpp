#include "rvelapch.h"
#include "LightSystem.h"
#include "Scene/Scene.h"
#include "Scene/Components.h"
#include "Renderer/RenderTypes.h"
#include "Renderer/Camera.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TextureAsset.h"
#include "Math/AABB.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/SkeletalMeshRendererComponent.h"
#include "Core/ProjectManager.h"
#include <algorithm>
#include <limits>
#include <cmath>

using namespace rv;

static std::vector<glm::vec4> GetFrustumCornersWorldSpace(const glm::mat4& proj, const glm::mat4& view)
{
	const auto inv = glm::inverse(proj * view);
	std::vector<glm::vec4> frustumCorners;
	frustumCorners.reserve(8);
	for (unsigned int x = 0; x < 2; ++x)
	{
		for (unsigned int y = 0; y < 2; ++y)
		{
			for (unsigned int z = 0; z < 2; ++z)
			{
				const glm::vec4 pt = inv * glm::vec4(
					2.0f * static_cast<float>(x) - 1.0f,
					2.0f * static_cast<float>(y) - 1.0f,
					2.0f * static_cast<float>(z) - 1.0f,
					1.0f);
				frustumCorners.push_back(pt / pt.w);
			}
		}
	}
	return frustumCorners;
}

std::vector<PointLight> LightSystem::CollectPointLights() noexcept {
	std::vector<PointLight> lights;
	lights.reserve(rv::MaxPointLights);
	int nextShadowIndex = 0;
	auto view = m_Scene.GetRegistry().view<PointLightComponent, TransformComponent>();
	for (auto e : view) {
		if (!m_Scene.IsEntityActive(e))
			continue;
		if (lights.size() >= rv::MaxPointLights)
			break;

		auto& light = m_Scene.GetComponent<PointLightComponent>(e);
		auto& t = m_Scene.GetComponent<TransformComponent>(e);
		PointLight data;
		data.position = t.GetWorldPosition();
		data.color = light.color;
		data.intensity = light.intensity;
		data.radius = light.radius;
		data.falloff = light.falloff;
		data.castShadows = light.castShadows && nextShadowIndex < rv::MaxPointLights;
		data.shadowIndex = data.castShadows ? nextShadowIndex++ : -1;
		data.shadowBias = light.shadowBias;
		data.normalBias = light.shadowBias * 0.1f;
		data.reverseCullFace = light.reverseCullFace;
		data.blurRadius = light.blurRadius;
		data.staticShadow = light.staticShadow;
		data.shadowDirty = light.shadowDirty;
		data.lensFlare = light.lensFlare;
		data.lensFlareIntensity = light.lensFlareIntensity;
		data.lensFlareScale = light.lensFlareScale;
		data.lightID = static_cast<uint32_t>(e);
		light.shadowDirty = false;
		lights.push_back(data);
	}
	return lights;
}

std::vector<SpotLight> LightSystem::CollectSpotLights() noexcept {
	std::vector<SpotLight> lights;
	lights.reserve(rv::MaxSpotLights);
	int nextShadowIndex = 0;
	auto view = m_Scene.GetRegistry().view<SpotLightComponent, TransformComponent>();
	for (auto e : view) {
		if (!m_Scene.IsEntityActive(e))
			continue;
		if (lights.size() >= rv::MaxSpotLights)
			break;

		auto& light = m_Scene.GetComponent<SpotLightComponent>(e);
		auto& t = m_Scene.GetComponent<TransformComponent>(e);
		SpotLight data;
		data.position = t.GetWorldPosition();
		data.direction = glm::normalize(t.GetForward());
		data.color = light.color;
		data.intensity = light.intensity;
		data.radius = light.radius;
		light.UpdateCutoffs();
		data.innerCutoff = light.innerCutoff;
		data.outerCutoff = light.outerCutoff;
		data.castShadows = light.castShadows && nextShadowIndex < rv::MaxSpotLights;
		data.shadowIndex = data.castShadows ? nextShadowIndex++ : -1;
		data.shadowBias = light.shadowBias;
		data.normalBias = light.shadowBias * 0.1f;
		data.reverseCullFace = light.reverseCullFace;
		data.blurRadius = light.blurRadius;
		data.staticShadow = light.staticShadow;
		data.shadowDirty = light.shadowDirty;
		data.lensFlare = light.lensFlare;
		data.lensFlareIntensity = light.lensFlareIntensity;
		data.lensFlareScale = light.lensFlareScale;
		data.lightID = static_cast<uint32_t>(e);
		light.shadowDirty = false;

		float fovDeg = std::min(170.0f, std::max(1.0f, light.outerAngle * 2.0f));
		glm::mat4 lightProj = glm::perspective(glm::radians(fovDeg), 1.0f, 0.1f, std::max(0.5f, light.radius));
		glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
		if (std::abs(glm::dot(up, data.direction)) > 0.99f)
			up = glm::vec3(0.0f, 0.0f, 1.0f);
		glm::mat4 lightView = glm::lookAt(data.position, data.position + data.direction, up);
		data.lightSpaceMatrix = lightProj * lightView;

		lights.push_back(data);
	}
	return lights;
}

std::optional<DirectionalLight> LightSystem::CollectDirectionalLight(Camera* camera) noexcept
{
	auto view = m_Scene.GetRegistry().view<DirectionalLightComponent, TransformComponent>();
	for (auto e : view) {
		if (!m_Scene.IsEntityActive(e))
			continue;

		auto& light = m_Scene.GetComponent<DirectionalLightComponent>(e);
		auto& t = m_Scene.GetComponent<TransformComponent>(e);
		DirectionalLight data;
		data.direction = glm::normalize(t.GetForward());
		data.color = light.color;
		data.intensity = light.intensity;
		data.shadowBias = light.shadowBias;
		data.normalBias = light.normalBias;
		data.castShadows = light.castShadows;
		data.contactShadows = light.contactShadows;
		data.reverseCullFace = light.reverseCullFace;
		data.blurRadius = light.blurRadius;
		data.staticShadow = light.staticShadow;
		data.shadowDirty = light.shadowDirty;
		data.lensFlare = light.lensFlare;
		data.lensFlareIntensity = light.lensFlareIntensity;
		data.lensFlareScale = light.lensFlareScale;
		data.lightID = static_cast<uint32_t>(e);
		light.shadowDirty = false;

		bool shouldBake = !light.hasBakedShadow ||
			data.shadowDirty ||
			light.bakedLightDir != data.direction;

		if (data.staticShadow)
		{
			if (!shouldBake)
			{
				for (int i = 0; i < NUM_SHADOW_CASCADES; ++i)
				{
					data.cascadeMatrices[i] = light.bakedCascadeMatrices[i];
					data.cascadeSplits[i] = light.bakedCascadeSplits[i];
				}
				data.lightSpace = data.cascadeMatrices[0];
				return data;
			}

			// Scene-wide orthographic shadow bounds
			AABB sceneAABB;
			auto meshView = m_Scene.GetRegistry().view<MeshRendererComponent>();
			for (auto entity : meshView)
			{
				const auto& mr = meshView.get<MeshRendererComponent>(entity);
				if (mr.IsCastShadow() && mr.worldAABB.IsValid())
				{
					sceneAABB.Expand(mr.worldAABB.min);
					sceneAABB.Expand(mr.worldAABB.max);
				}
			}

			auto skelView = m_Scene.GetRegistry().view<SkeletalMeshRendererComponent>();
			for (auto entity : skelView)
			{
				const auto& smr = skelView.get<SkeletalMeshRendererComponent>(entity);
				if (smr.IsCastShadow() && smr.worldAABB.IsValid())
				{
					sceneAABB.Expand(smr.worldAABB.min);
					sceneAABB.Expand(smr.worldAABB.max);
				}
			}

			glm::vec3 center(0.0f);
			float radius = 50.0f;
			if (sceneAABB.IsValid())
			{
				center = sceneAABB.Center();
				glm::vec3 size = sceneAABB.Size();
				radius = glm::length(size) * 0.5f + 10.0f;
			}
			radius = std::max(radius, 15.0f);

			glm::vec3 lightDir = data.direction;
			glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
			if (std::abs(glm::dot(up, lightDir)) > 0.99f)
				up = glm::vec3(0.0f, 0.0f, 1.0f);

			float eyeDistance = radius * 2.0f + 50.0f;
			glm::vec3 lightEye = center - lightDir * eyeDistance;
			glm::mat4 lightView = glm::lookAt(lightEye, center, up);

			float minX = -radius;
			float maxX =  radius;
			float minY = -radius;
			float maxY =  radius;
			float zNear = 0.1f;
			float zFar = eyeDistance + radius + 100.0f;

			glm::mat4 lightProj = glm::ortho(minX, maxX, minY, maxY, zNear, zFar);
			glm::mat4 sceneLightSpace = lightProj * lightView;

			light.hasBakedShadow = true;
			light.bakedLightDir = data.direction;
			for (int i = 0; i < NUM_SHADOW_CASCADES; ++i)
			{
				data.cascadeMatrices[i] = sceneLightSpace;
				data.cascadeSplits[i] = 100000.0f;
				light.bakedCascadeMatrices[i] = sceneLightSpace;
				light.bakedCascadeSplits[i] = 100000.0f;
			}
			data.lightSpace = sceneLightSpace;
			return data;
		}

		int cascadeCount = 3;
		uint32_t shadowResolution = 2048;
		bool cacheFarCascades = true;
		int farCascadeInterval = 3;
		if (auto project = ProjectManager::GetActiveProject())
		{
			const auto& settings = project->GetSettings();
			cascadeCount = std::clamp(settings.shadowCascadeCount, 1, NUM_SHADOW_CASCADES);
			shadowResolution = std::max(256u, settings.shadowResolution);
			cacheFarCascades = settings.shadowCacheFarCascades;
			farCascadeInterval = std::max(1, settings.shadowFarCascadeInterval);
		}
		data.cascadeCount = cascadeCount;

		float nearClip = camera ? camera->NearClip : 0.1f;
		float farClip = camera ? camera->FarClip : 1000.0f;
		float shadowDistance = std::min(farClip, std::max(10.0f, light.shadowDistance));
		float lambda = std::clamp(light.cascadeLambda, 0.0f, 1.0f);

		for (int i = 0; i < cascadeCount; ++i)
		{
			float p = static_cast<float>(i + 1) / static_cast<float>(cascadeCount);
			float logSplit = nearClip * std::pow(shadowDistance / nearClip, p);
			float uniformSplit = nearClip + (shadowDistance - nearClip) * p;
			data.cascadeSplits[i] = lambda * logSplit + (1.0f - lambda) * uniformSplit;
		}
		for (int i = cascadeCount; i < NUM_SHADOW_CASCADES; ++i)
			data.cascadeSplits[i] = shadowDistance;

		bool forceAll = !m_CascadeCache.valid ||
			data.shadowDirty ||
			m_CascadeCache.lightID != data.lightID ||
			m_CascadeCache.direction != data.direction ||
			m_CascadeCache.cascadeCount != cascadeCount ||
			m_CascadeCache.shadowResolution != shadowResolution ||
			m_CascadeCache.shadowDistance != shadowDistance ||
			m_CascadeCache.cascadeLambda != lambda;

		glm::vec3 lightDir = data.direction;
		glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
		if (std::abs(glm::dot(up, lightDir)) > 0.99f)
			up = glm::vec3(0.0f, 0.0f, 1.0f);

		for (int i = 0; i < cascadeCount; ++i)
		{
			bool needsUpdate = forceAll || i == 0 || !cacheFarCascades || farCascadeInterval <= 1;
			if (!needsUpdate)
			{
				uint64_t period = static_cast<uint64_t>(farCascadeInterval);
				needsUpdate = ((m_CascadeCache.frameIndex + static_cast<uint64_t>(i - 1)) % period) == 0;
			}
			data.cascadeNeedsUpdate[i] = needsUpdate;

			if (!needsUpdate)
			{
				data.cascadeMatrices[i] = m_CascadeCache.cascadeMatrices[i];
				continue;
			}

			float prevSplit = (i == 0) ? nearClip : data.cascadeSplits[i - 1];
			float currSplit = data.cascadeSplits[i];

			glm::mat4 cascadeProj;
			if (camera && camera->ProjectionType == Camera::Projection::Perspective)
			{
				cascadeProj = glm::perspective(
					glm::radians(camera->FOV),
					camera->GetAspectRatio(),
					prevSplit,
					currSplit
				);
			}
			else if (camera)
			{
				float orthoSize = camera->OrthoSize;
				float aspect = camera->GetAspectRatio();
				cascadeProj = glm::ortho(-orthoSize * aspect, orthoSize * aspect, -orthoSize, orthoSize, prevSplit, currSplit);
			}
			else
			{
				cascadeProj = glm::perspective(glm::radians(90.0f), 16.0f / 9.0f, prevSplit, currSplit);
			}

			glm::mat4 viewMatrix = camera ? camera->GetViewMatrix() : glm::mat4(1.0f);
			// Compute the bounding sphere in view space so camera motion cannot change its radius.
			auto corners = GetFrustumCornersWorldSpace(cascadeProj, glm::mat4(1.0f));

			glm::vec3 center(0.0f);
			for (const auto& v : corners)
				center += glm::vec3(v);
			center /= static_cast<float>(corners.size());

			float radius = 0.0f;
			for (const auto& v : corners)
			{
				float dist = glm::length(glm::vec3(v) - center);
				radius = std::max(radius, dist);
			}
			radius = std::ceil(radius * 16.0f) / 16.0f;
			center = glm::vec3(glm::inverse(viewMatrix) * glm::vec4(center, 1.0f));

			const float shadowMapResolution = static_cast<float>(shadowResolution);
			float worldUnitsPerTexel = (2.0f * radius) / shadowMapResolution;
			radius = std::ceil(radius / worldUnitsPerTexel) * worldUnitsPerTexel;
			worldUnitsPerTexel = (2.0f * radius) / shadowMapResolution;

			glm::mat4 tempLightView = glm::lookAt(-lightDir * 100.0f, glm::vec3(0.0f), up);
			glm::vec3 centerLightSpace = glm::vec3(tempLightView * glm::vec4(center, 1.0f));

			const glm::vec2 texelCenter = glm::floor(glm::vec2(centerLightSpace) / worldUnitsPerTexel);

			float eyeDistance = std::max(radius * 2.5f + 250.0f, 350.0f);
			// Reuse the light basis exactly. Keep depth stable within the existing 200-unit padding.
			float centerZ = centerLightSpace.z - tempLightView[3].z;
			if (i == 0)
				centerZ = std::round(centerZ / 16.0f) * 16.0f;
			glm::mat4 lightView = tempLightView;
			lightView[3] = glm::vec4(0.0f, 0.0f, -centerZ - eyeDistance, 1.0f);

			float minX = -radius;
			float maxX =  radius;
			float minY = -radius;
			float maxY =  radius;

			float zNear = 0.1f;
			float zFar = eyeDistance + radius + 200.0f;

			glm::mat4 lightProj = glm::ortho(minX, maxX, minY, maxY, zNear, zFar);

			data.cascadeMatrices[i] = lightProj * lightView;
			// Apply the snapped translation in clip space without a world-space round trip.
			data.cascadeMatrices[i][3].x = -2.0f * texelCenter.x / shadowMapResolution;
			data.cascadeMatrices[i][3].y = -2.0f * texelCenter.y / shadowMapResolution;
			m_CascadeCache.cascadeMatrices[i] = data.cascadeMatrices[i];
		}

		for (int i = cascadeCount; i < NUM_SHADOW_CASCADES; ++i)
		{
			data.cascadeNeedsUpdate[i] = false;
			data.cascadeMatrices[i] = data.cascadeMatrices[cascadeCount - 1];
		}

		m_CascadeCache.valid = true;
		m_CascadeCache.lightID = data.lightID;
		m_CascadeCache.direction = data.direction;
		m_CascadeCache.cascadeCount = cascadeCount;
		m_CascadeCache.shadowResolution = shadowResolution;
		m_CascadeCache.shadowDistance = shadowDistance;
		m_CascadeCache.cascadeLambda = lambda;
		m_CascadeCache.frameIndex++;

		data.lightSpace = data.cascadeMatrices[0];



		return data;
	}
	return std::nullopt;
}

std::optional<DirectionalLight> LightSystem::CollectDirectionalLight(glm::vec3 cameraPos) noexcept
{
	return CollectDirectionalLight(nullptr);
}
