#pragma once
#include "Renderer/Light.h"
#include <array>

namespace rv {

class Scene;
class Camera;

class LightSystem
{
public:
	LightSystem(Scene& scene) : m_Scene(scene) {}
	std::vector<PointLight> CollectPointLights() noexcept;
	std::vector<SpotLight> CollectSpotLights() noexcept;
	std::optional<DirectionalLight> CollectDirectionalLight(Camera* camera) noexcept;
	std::optional<DirectionalLight> CollectDirectionalLight(glm::vec3 cameraPos) noexcept;

private:
	struct CascadeCacheState
	{
		bool valid = false;
		uint32_t lightID = 0;
		glm::vec3 direction{ 0.0f };
		int cascadeCount = 0;
		uint32_t shadowResolution = 0;
		float shadowDistance = 0.0f;
		float cascadeLambda = 0.0f;
		uint64_t frameIndex = 0;
		glm::mat4 cascadeMatrices[NUM_SHADOW_CASCADES]{};
	};

	Scene& m_Scene;
	CascadeCacheState m_CascadeCache;
};

}