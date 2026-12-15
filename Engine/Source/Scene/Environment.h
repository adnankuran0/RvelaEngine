#pragma once
#include "Renderer/Skybox.h"
#include "Renderer/DynamicSky.h"
#include "Asset/AssetUUID.h"
#include "nlohmann/json.hpp"

namespace rv {

enum class TonemapMode : int
{
	None = 0,
	ACES = 1,
	AgX = 2,
	PBRNeutral = 3,
	Filmic = 4,
	Reinhard = 5
};

class Environment
{
public:
	Environment()
	{
		m_Skybox.SetSkyMode(Sky_Mode);
		DynamicSky_State = DynamicSky::ComputeState(DynamicSky, 0.0f);
	}

	SkyMode Sky_Mode = SkyMode::DynamicSky;
	DynamicSkySettings DynamicSky;
	DynamicSkyState DynamicSky_State;

	bool Lighting_IBL = true;
	float Lighting_IBLIntensity = 0.5f;
	glm::vec3 Lighting_AmbientColor = glm::vec3(1.0f, 1.0f, 1.0f);
	float Lighting_AmbientIntensity = 0.5f;

	bool SSAO = true;
	bool SSAO_HalfResolution = true;
	float SSAO_Radius = 1.0f;
	float SSAO_Bias = 0.025f;
	float SSAO_Intensity = 1.0f;

	bool ContactShadows = true;
	bool ContactShadows_HalfResolution = true;
	float ContactShadows_Distance = 0.3f;
	float ContactShadows_Thickness = 0.05f;
	float ContactShadows_Bias = 0.005f;
	float ContactShadows_Intensity = 1.0f;
	int ContactShadows_Steps = 16;

	bool SSR = true;
	bool SSR_HalfResolution = true;
	int SSR_MaxSteps = 64;
	float SSR_MaxDistance = 10.0f;
	float SSR_Thickness = 0.15f;
	float SSR_EdgeFade = 0.10f;
	float SSR_MaxRoughness = 0.6f;

	bool SSGI = true;
	bool SSGI_HalfResolution = true;
	float SSGI_Intensity = 1.0f;
	float SSGI_Radius = 3.0f;
	int SSGI_Steps = 16;

	bool Bloom = true;
	float Bloom_Intensity = 1.0f;
	float Bloom_Treshold = 1.0f;
	float Bloom_Knee = 0.5f;

	bool LensFlare = true;
	float LensFlare_Intensity = 0.75f;
	float LensFlare_StarburstIntensity = 0.25f;
	float LensFlare_GhostIntensity = 0.4f;
	int LensFlare_GhostCount = 5;
	float LensFlare_GhostSpacing = 0.35f;
	float LensFlare_HaloIntensity = 0.4f;
	float LensFlare_HaloRadius = 0.45f;
	float LensFlare_AnamorphicIntensity = 0.35f;
	float LensFlare_ChromaticDispersion = 0.015f;
	float LensFlare_FadeSpeed = 30.0f;
	bool LensFlare_DirtEnabled = false;
	float LensFlare_DirtIntensity = 1.0f;
	AssetUUID LensFlare_DirtUUID = AssetUUID::Invalid();

	void SetLensFlareDirt(const AssetUUID& uuid) { LensFlare_DirtUUID = uuid; }
	void ClearLensFlareDirt() { LensFlare_DirtUUID = AssetUUID::Invalid(); }
	const AssetUUID& GetLensFlareDirtUUID() const { return LensFlare_DirtUUID; }

	bool MotionBlur = true;
	float MotionBlur_Intensity = 1.0f;
	int MotionBlur_Samples = 16;
	float MotionBlur_MaxVelocity = 0.08f;

	bool DoF = false;
	float DoF_FocusDistance = 10.0f;
	float DoF_FocusRange = 4.0f;
	float DoF_NearTransition = 3.0f;
	float DoF_FarTransition = 8.0f;
	float DoF_MaxBlurRadius = 8.0f;
	bool DoF_AutoFocus = false;
	float DoF_AutoFocusSpeed = 5.0f;

	TonemapMode PostProcess_TonemapMode = TonemapMode::ACES;
	float PostProcess_Gamma = 2.2f;
	bool PostProcess_Dithering = true;

	float PostProcess_Exposure = 1.0f;
	bool PostProcess_AutoExposure = false;
	float PostProcess_AutoExposureMin = 0.2f;
	float PostProcess_AutoExposureMax = 5.0f;
	float PostProcess_AutoExposureSpeedUp = 3.0f;
	float PostProcess_AutoExposureSpeedDown = 1.0f;
	float PostProcess_AutoExposureTarget = 0.18f;

	float PostProcess_Temperature = 0.0f;
	float PostProcess_Tint = 0.0f;
	glm::vec3 PostProcess_ColorFilter = glm::vec3(1.0f, 1.0f, 1.0f);
	float PostProcess_HueShift = 0.0f;
	float PostProcess_Brightness = 0.0f;
	float PostProcess_Contrast = 1.0f;
	float PostProcess_Saturation = 1.0f;

	bool PostProcess_VignetteEnabled = true;
	glm::vec3 PostProcess_VignetteColor = glm::vec3(0.0f, 0.0f, 0.0f);
	float PostProcess_VignetteIntensity = 0.25f;
	float PostProcess_VignetteSmoothness = 0.5f;
	float PostProcess_VignetteRoundness = 1.0f;

	bool PostProcess_ChromaticAberrationEnabled = true;
	float PostProcess_ChromaticStrength = 0.01f;

	bool PostProcess_FilmGrainEnabled = false;
	float PostProcess_FilmGrainIntensity = 0.15f;
	float PostProcess_FilmGrainResponse = 0.8f;

	bool PostProcess_SharpenEnabled = false;
	float PostProcess_SharpenIntensity = 0.35f;

	bool PostProcess_PixelizeEnabled = false;
	int PostProcess_PixelizeScale = 4;
	bool PostProcess_PosterizeEnabled = false;
	int PostProcess_PosterizeLevels = 16;
	bool PostProcess_OrderedDithering = false;

	bool PostProcess_LUTEnabled = false;
	float PostProcess_LUTIntensity = 1.0f;
	AssetUUID PostProcess_LUTUUID = AssetUUID::Invalid();

	void SetLUT(const AssetUUID& uuid) { PostProcess_LUTUUID = uuid; }
	void ClearLUT() { PostProcess_LUTUUID = AssetUUID::Invalid(); }
	const AssetUUID& GetLUTUUID() const { return PostProcess_LUTUUID; }

	bool Fog_Enabled = true;
	glm::vec3 Fog_Color = glm::vec3(0.65f, 0.75f, 0.85f);
	float Fog_Density = 0.002f;
	float Fog_Start = 5.0f;
	float Fog_End = 80.0f;
	int Fog_Mode = 1; // 0: Linear, 1: Exponential, 2: Exponential Squared

	bool VolumetricFog = false;
	bool VolumetricFog_HalfResolution = true;
	int VolumetricFog_Steps = 24;
	float VolumetricFog_Density = 0.02f;
	float VolumetricFog_Extinction = 0.015f;
	float VolumetricFog_Anisotropy = 0.65f;
	float VolumetricFog_MaxDistance = 60.0f;
	float VolumetricFog_HeightFalloff = 0.05f;
	float VolumetricFog_BaseHeight = 0.0f;
	float VolumetricFog_Intensity = 1.0f;
	float VolumetricFog_AmbientIntensity = 0.15f;
	glm::vec3 VolumetricFog_Color = glm::vec3(1.0f, 1.0f, 1.0f);

	void CopySettingsFrom(const Environment& other)
	{
		Sky_Mode = other.Sky_Mode;
		DynamicSky = other.DynamicSky;
		DynamicSky_State = other.DynamicSky_State;
		m_Skybox.SetSkyMode(Sky_Mode);

		Lighting_IBL = other.Lighting_IBL;
		Lighting_IBLIntensity = other.Lighting_IBLIntensity;
		Lighting_AmbientColor = other.Lighting_AmbientColor;
		Lighting_AmbientIntensity = other.Lighting_AmbientIntensity;

		SSAO = other.SSAO;
		SSAO_HalfResolution = other.SSAO_HalfResolution;
		SSAO_Radius = other.SSAO_Radius;
		SSAO_Bias = other.SSAO_Bias;
		SSAO_Intensity = other.SSAO_Intensity;

		ContactShadows = other.ContactShadows;
		ContactShadows_HalfResolution = other.ContactShadows_HalfResolution;
		ContactShadows_Distance = other.ContactShadows_Distance;
		ContactShadows_Thickness = other.ContactShadows_Thickness;
		ContactShadows_Bias = other.ContactShadows_Bias;
		ContactShadows_Intensity = other.ContactShadows_Intensity;
		ContactShadows_Steps = other.ContactShadows_Steps;

		SSR = other.SSR;
		SSR_HalfResolution = other.SSR_HalfResolution;
		SSR_MaxSteps = other.SSR_MaxSteps;
		SSR_MaxDistance = other.SSR_MaxDistance;
		SSR_Thickness = other.SSR_Thickness;
		SSR_EdgeFade = other.SSR_EdgeFade;
		SSR_MaxRoughness = other.SSR_MaxRoughness;

		SSGI = other.SSGI;
		SSGI_HalfResolution = other.SSGI_HalfResolution;
		SSGI_Intensity = other.SSGI_Intensity;
		SSGI_Radius = other.SSGI_Radius;
		SSGI_Steps = other.SSGI_Steps;

		Bloom = other.Bloom;
		Bloom_Intensity = other.Bloom_Intensity;
		Bloom_Treshold = other.Bloom_Treshold;
		Bloom_Knee = other.Bloom_Knee;

		LensFlare = other.LensFlare;
		LensFlare_Intensity = other.LensFlare_Intensity;
		LensFlare_StarburstIntensity = other.LensFlare_StarburstIntensity;
		LensFlare_GhostIntensity = other.LensFlare_GhostIntensity;
		LensFlare_GhostCount = other.LensFlare_GhostCount;
		LensFlare_GhostSpacing = other.LensFlare_GhostSpacing;
		LensFlare_HaloIntensity = other.LensFlare_HaloIntensity;
		LensFlare_HaloRadius = other.LensFlare_HaloRadius;
		LensFlare_AnamorphicIntensity = other.LensFlare_AnamorphicIntensity;
		LensFlare_ChromaticDispersion = other.LensFlare_ChromaticDispersion;
		LensFlare_FadeSpeed = other.LensFlare_FadeSpeed;
		LensFlare_DirtEnabled = other.LensFlare_DirtEnabled;
		LensFlare_DirtIntensity = other.LensFlare_DirtIntensity;
		LensFlare_DirtUUID = other.LensFlare_DirtUUID;

		MotionBlur = other.MotionBlur;
		MotionBlur_Intensity = other.MotionBlur_Intensity;
		MotionBlur_Samples = other.MotionBlur_Samples;
		MotionBlur_MaxVelocity = other.MotionBlur_MaxVelocity;

		PostProcess_TonemapMode = other.PostProcess_TonemapMode;
		PostProcess_Gamma = other.PostProcess_Gamma;
		PostProcess_Dithering = other.PostProcess_Dithering;

		PostProcess_Exposure = other.PostProcess_Exposure;
		PostProcess_AutoExposure = other.PostProcess_AutoExposure;
		PostProcess_AutoExposureMin = other.PostProcess_AutoExposureMin;
		PostProcess_AutoExposureMax = other.PostProcess_AutoExposureMax;
		PostProcess_AutoExposureSpeedUp = other.PostProcess_AutoExposureSpeedUp;
		PostProcess_AutoExposureSpeedDown = other.PostProcess_AutoExposureSpeedDown;
		PostProcess_AutoExposureTarget = other.PostProcess_AutoExposureTarget;

		PostProcess_Temperature = other.PostProcess_Temperature;
		PostProcess_Tint = other.PostProcess_Tint;
		PostProcess_ColorFilter = other.PostProcess_ColorFilter;
		PostProcess_HueShift = other.PostProcess_HueShift;
		PostProcess_Brightness = other.PostProcess_Brightness;
		PostProcess_Contrast = other.PostProcess_Contrast;
		PostProcess_Saturation = other.PostProcess_Saturation;

		PostProcess_VignetteEnabled = other.PostProcess_VignetteEnabled;
		PostProcess_VignetteColor = other.PostProcess_VignetteColor;
		PostProcess_VignetteIntensity = other.PostProcess_VignetteIntensity;
		PostProcess_VignetteSmoothness = other.PostProcess_VignetteSmoothness;
		PostProcess_VignetteRoundness = other.PostProcess_VignetteRoundness;

		PostProcess_ChromaticAberrationEnabled = other.PostProcess_ChromaticAberrationEnabled;
		PostProcess_ChromaticStrength = other.PostProcess_ChromaticStrength;

		PostProcess_FilmGrainEnabled = other.PostProcess_FilmGrainEnabled;
		PostProcess_FilmGrainIntensity = other.PostProcess_FilmGrainIntensity;
		PostProcess_FilmGrainResponse = other.PostProcess_FilmGrainResponse;

		PostProcess_SharpenEnabled = other.PostProcess_SharpenEnabled;
		PostProcess_SharpenIntensity = other.PostProcess_SharpenIntensity;

		PostProcess_PixelizeEnabled = other.PostProcess_PixelizeEnabled;
		PostProcess_PixelizeScale = other.PostProcess_PixelizeScale;
		PostProcess_PosterizeEnabled = other.PostProcess_PosterizeEnabled;
		PostProcess_PosterizeLevels = other.PostProcess_PosterizeLevels;
		PostProcess_OrderedDithering = other.PostProcess_OrderedDithering;

		PostProcess_LUTEnabled = other.PostProcess_LUTEnabled;
		PostProcess_LUTIntensity = other.PostProcess_LUTIntensity;
		PostProcess_LUTUUID = other.PostProcess_LUTUUID;

		Fog_Enabled = other.Fog_Enabled;
		Fog_Color = other.Fog_Color;
		Fog_Density = other.Fog_Density;
		Fog_Start = other.Fog_Start;
		Fog_End = other.Fog_End;
		Fog_Mode = other.Fog_Mode;

		VolumetricFog = other.VolumetricFog;
		VolumetricFog_HalfResolution = other.VolumetricFog_HalfResolution;
		VolumetricFog_Steps = other.VolumetricFog_Steps;
		VolumetricFog_Density = other.VolumetricFog_Density;
		VolumetricFog_Extinction = other.VolumetricFog_Extinction;
		VolumetricFog_Anisotropy = other.VolumetricFog_Anisotropy;
		VolumetricFog_MaxDistance = other.VolumetricFog_MaxDistance;
		VolumetricFog_HeightFalloff = other.VolumetricFog_HeightFalloff;
		VolumetricFog_BaseHeight = other.VolumetricFog_BaseHeight;
		VolumetricFog_Intensity = other.VolumetricFog_Intensity;
		VolumetricFog_AmbientIntensity = other.VolumetricFog_AmbientIntensity;
		VolumetricFog_Color = other.VolumetricFog_Color;
	}

	Environment& operator=(const Environment& other)
	{
		if (this != &other)
		{
			CopySettingsFrom(other);
		}
		return *this;
	}

	Skybox& GetSkybox() { return m_Skybox; }

	void UpdateDynamicSky(class Scene& scene, float dt);

	nlohmann::json Serialize();
	void Deserialize(const nlohmann::json& j);
private:
	Skybox m_Skybox;

};

}
