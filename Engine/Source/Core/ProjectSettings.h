#pragma once
#include <string>
#include <vector>
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include "Renderer/Sampler.h"

namespace rv {

enum class StretchMode
{
	Disabled = 0,
	CanvasItems = 1,
	Viewport = 2
};

enum class StretchAspect
{
	Ignore = 0,
	Keep = 1,
	KeepWidth = 2,
	KeepHeight = 3,
	Expand = 4
};

enum class WindowMode
{
	Windowed = 0,
	Minimized = 1,
	Maximized = 2,
	Fullscreen = 3,
	ExclusiveFullscreen = 4
};

enum class ScalingFilter
{
	Linear = 0,
	Nearest = 1
};

enum class AntiAliasingMode
{
	None = 0,
	FXAA = 1,
	SMAA = 2,
	TAA = 3
};

enum class SMAAQuality
{
	Low = 0,
	Medium = 1,
	High = 2,
	Ultra = 3
};

struct AutoloadEntry
{
	std::string name;
	std::string path;
	bool enabled = true;
};

struct ProjectSettings
{
	static constexpr const char* AssetDirectory = "Assets";
	static constexpr const char* CacheDirectory = "Assets/.cache";
	std::string name = "Untitled";
	std::string startScene = "Assets/Scenes/main.rscene";

	uint32_t viewportWidth = 1920;
	uint32_t viewportHeight = 1080;

	uint32_t windowWidth = 1600;
	uint32_t windowHeight = 900;

	bool overrideWindowSize = false;
	uint32_t windowOverrideWidth = 1280;
	uint32_t windowOverrideHeight = 720;

	WindowMode windowMode = WindowMode::Windowed;
	bool resizable = true;
	bool borderless = false;
	bool vsync = true;
	int maxFPS = 0;

	std::string iconPath = "";
	std::string cursorIconPath = "";
	int cursorHotspotX = 0;
	int cursorHotspotY = 0;

	StretchMode stretchMode = StretchMode::Viewport;
	StretchAspect stretchAspect = StretchAspect::Keep;
	ScalingFilter scalingFilter = ScalingFilter::Linear;

	uint32_t msaaSamples = 1;
	static constexpr AntiAliasingMode DefaultAAMode = AntiAliasingMode::TAA;
	AntiAliasingMode aaMode = DefaultAAMode;
	SMAAQuality smaaQuality = SMAAQuality::High;
	float taaSharpness = 0.25f;
	bool temporalDenoising = true;
	bool fxaaEnabled = (aaMode == AntiAliasingMode::FXAA);

	// Shadows Quality
	uint32_t shadowResolution = 2048; // Directional shadow map resolution
	uint32_t pointShadowResolution = 512;
	uint32_t spotShadowResolution = 1024;
	int shadowCascadeCount = 3;
	ShadowFilterMode shadowFilterMode = ShadowFilterMode::PCF;
	ShadowFilterQuality shadowFilterQuality = ShadowFilterQuality::Medium;
	bool shadowCacheFarCascades = true;
	int shadowFarCascadeInterval = 8;

	// SSAO Quality
	bool ssaoHalfResolution = true;
	int ssaoSliceCount = 3;
	int ssaoStepCount = 3;

	// Contact Shadows Quality
	bool contactShadowsHalfResolution = true;
	int contactShadowsSteps = 16;

	// SSR Quality
	bool ssrHalfResolution = true;
	int ssrMaxSteps = 64;

	// SSGI Quality
	bool ssgiHalfResolution = true;
	int ssgiSteps = 16;

	// Volumetric Fog Quality
	bool volumetricFogHalfResolution = true;
	int volumetricFogSteps = 24;

	// Motion Blur Quality
	int motionBlurSamples = 16;

	TextureFilter defaultTextureFilter = TextureFilter::LinearMipmap;
	TextureWrap defaultTextureWrap = TextureWrap::Repeat;
	TextureAnisotropy defaultAnisotropy = TextureAnisotropy::Aniso8x;
	float textureMipBias = 0.0f;

	std::vector<AutoloadEntry> autoloads;

	// Physics Settings
	glm::vec3 physicsGravity = glm::vec3(0.0f, -9.81f, 0.0f);
	int physicsTicksPerSecond = 60;
	int physicsSubSteps = 2;
	uint32_t physicsMaxBodies = 1024;
	uint32_t physicsMaxBodyPairs = 1024;
	uint32_t physicsMaxContactConstraints = 1024;

	std::array<std::string, 32> physicsLayerNames = {
		"Default", "", "", "", "", "", "", "",
		"", "", "", "", "", "", "", "",
		"", "", "", "", "", "", "", "",
		"", "", "", "", "", "", "", ""
	};

	const std::string& GetPhysicsLayerName(uint32_t layer1Based) const
	{
		static const std::string s_Empty = "";
		if (layer1Based >= 1 && layer1Based <= 32)
			return physicsLayerNames[layer1Based - 1];
		return s_Empty;
	}

	const std::string& GetPhysicsLayerNameByBit(uint32_t bitIndex) const
	{
		static const std::string s_Empty = "";
		if (bitIndex < 32)
			return physicsLayerNames[bitIndex];
		return s_Empty;
	}

	void SetPhysicsLayerName(uint32_t layer1Based, const std::string& name)
	{
		if (layer1Based >= 1 && layer1Based <= 32)
			physicsLayerNames[layer1Based - 1] = name;
	}

	uint32_t GetPhysicsLayerMask(const std::string& name) const
	{
		if (name.empty()) return 0;
		for (size_t i = 0; i < physicsLayerNames.size(); ++i)
		{
			if (physicsLayerNames[i] == name)
				return 1u << i;
		}
		return 0;
	}
};

}
