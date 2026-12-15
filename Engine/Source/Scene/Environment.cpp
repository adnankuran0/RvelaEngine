#include "rvelapch.h"
#include "Environment.h"
#include "Scene.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/TransformComponent.h"
#include <algorithm>

using namespace rv;
using json = nlohmann::json;

json Environment::Serialize()
{
    json j;

    j["Sky_Mode"] = static_cast<int>(Sky_Mode);
    j["DynamicSky"] = DynamicSky.Serialize();

    j["Lighting_IBL"] = Lighting_IBL;
    j["Lighting_IBLIntensity"] = Lighting_IBLIntensity;
    j["Lighting_AmbientColor"] = {
        Lighting_AmbientColor.x,
        Lighting_AmbientColor.y,
        Lighting_AmbientColor.z
    };
    j["Lighting_AmbientIntensity"] = Lighting_AmbientIntensity;

    j["SSAO"] = SSAO;
    j["SSAO_HalfResolution"] = SSAO_HalfResolution;
    j["SSAO_Radius"] = SSAO_Radius;
    j["SSAO_Bias"] = SSAO_Bias;
    j["SSAO_Intensity"] = SSAO_Intensity;

    j["ContactShadows"] = ContactShadows;
    j["ContactShadows_HalfResolution"] = ContactShadows_HalfResolution;
    j["ContactShadows_Distance"] = ContactShadows_Distance;
    j["ContactShadows_Thickness"] = ContactShadows_Thickness;
    j["ContactShadows_Bias"] = ContactShadows_Bias;
    j["ContactShadows_Intensity"] = ContactShadows_Intensity;
    j["ContactShadows_Steps"] = ContactShadows_Steps;

    j["SSR"] = SSR;
    j["SSR_HalfResolution"] = SSR_HalfResolution;
    j["SSR_MaxSteps"] = SSR_MaxSteps;
    j["SSR_MaxDistance"] = SSR_MaxDistance;
    j["SSR_Thickness"] = SSR_Thickness;
    j["SSR_EdgeFade"] = SSR_EdgeFade;
    j["SSR_MaxRoughness"] = SSR_MaxRoughness;

    j["SSGI"] = SSGI;
    j["SSGI_HalfResolution"] = SSGI_HalfResolution;
    j["SSGI_Intensity"] = SSGI_Intensity;
    j["SSGI_Radius"] = SSGI_Radius;
    j["SSGI_Steps"] = SSGI_Steps;

    j["Bloom"] = Bloom;
    j["Bloom_Intensity"] = Bloom_Intensity;
    j["Bloom_Treshold"] = Bloom_Treshold;
    j["Bloom_Knee"] = Bloom_Knee;

    j["LensFlare"] = LensFlare;
    j["LensFlare_Intensity"] = LensFlare_Intensity;
    j["LensFlare_StarburstIntensity"] = LensFlare_StarburstIntensity;
    j["LensFlare_GhostIntensity"] = LensFlare_GhostIntensity;
    j["LensFlare_GhostCount"] = LensFlare_GhostCount;
    j["LensFlare_GhostSpacing"] = LensFlare_GhostSpacing;
    j["LensFlare_HaloIntensity"] = LensFlare_HaloIntensity;
    j["LensFlare_HaloRadius"] = LensFlare_HaloRadius;
    j["LensFlare_AnamorphicIntensity"] = LensFlare_AnamorphicIntensity;
    j["LensFlare_ChromaticDispersion"] = LensFlare_ChromaticDispersion;
    j["LensFlare_FadeSpeed"] = LensFlare_FadeSpeed;
    j["LensFlare_DirtEnabled"] = LensFlare_DirtEnabled;
    j["LensFlare_DirtIntensity"] = LensFlare_DirtIntensity;
    j["LensFlare_DirtUUID"] = LensFlare_DirtUUID.IsValid() ? LensFlare_DirtUUID.ToString() : "";

    j["MotionBlur"] = MotionBlur;
    j["MotionBlur_Intensity"] = MotionBlur_Intensity;
    j["MotionBlur_Samples"] = MotionBlur_Samples;
    j["MotionBlur_MaxVelocity"] = MotionBlur_MaxVelocity;

    j["DoF"] = DoF;
    j["DoF_FocusDistance"] = DoF_FocusDistance;
    j["DoF_FocusRange"] = DoF_FocusRange;
    j["DoF_NearTransition"] = DoF_NearTransition;
    j["DoF_FarTransition"] = DoF_FarTransition;
    j["DoF_MaxBlurRadius"] = DoF_MaxBlurRadius;
    j["DoF_AutoFocus"] = DoF_AutoFocus;
    j["DoF_AutoFocusSpeed"] = DoF_AutoFocusSpeed;

    j["PostProcess_TonemapMode"] = static_cast<int>(PostProcess_TonemapMode);
    j["PostProcess_Gamma"] = PostProcess_Gamma;
    j["PostProcess_Dithering"] = PostProcess_Dithering;

    j["PostProcess_Exposure"] = PostProcess_Exposure;
    j["PostProcess_AutoExposure"] = PostProcess_AutoExposure;
    j["PostProcess_AutoExposureMin"] = PostProcess_AutoExposureMin;
    j["PostProcess_AutoExposureMax"] = PostProcess_AutoExposureMax;
    j["PostProcess_AutoExposureSpeedUp"] = PostProcess_AutoExposureSpeedUp;
    j["PostProcess_AutoExposureSpeedDown"] = PostProcess_AutoExposureSpeedDown;
    j["PostProcess_AutoExposureTarget"] = PostProcess_AutoExposureTarget;

    j["PostProcess_Temperature"] = PostProcess_Temperature;
    j["PostProcess_Tint"] = PostProcess_Tint;
    j["PostProcess_ColorFilter"] = { PostProcess_ColorFilter.r, PostProcess_ColorFilter.g, PostProcess_ColorFilter.b };
    j["PostProcess_HueShift"] = PostProcess_HueShift;
    j["PostProcess_Brightness"] = PostProcess_Brightness;
    j["PostProcess_Contrast"] = PostProcess_Contrast;
    j["PostProcess_Saturation"] = PostProcess_Saturation;

    j["PostProcess_VignetteEnabled"] = PostProcess_VignetteEnabled;
    j["PostProcess_VignetteColor"] = { PostProcess_VignetteColor.r, PostProcess_VignetteColor.g, PostProcess_VignetteColor.b };
    j["PostProcess_VignetteIntensity"] = PostProcess_VignetteIntensity;
    j["PostProcess_VignetteSmoothness"] = PostProcess_VignetteSmoothness;
    j["PostProcess_VignetteRoundness"] = PostProcess_VignetteRoundness;

    j["PostProcess_ChromaticAberrationEnabled"] = PostProcess_ChromaticAberrationEnabled;
    j["PostProcess_ChromaticStrength"] = PostProcess_ChromaticStrength;

    j["PostProcess_FilmGrainEnabled"] = PostProcess_FilmGrainEnabled;
    j["PostProcess_FilmGrainIntensity"] = PostProcess_FilmGrainIntensity;
    j["PostProcess_FilmGrainResponse"] = PostProcess_FilmGrainResponse;

    j["PostProcess_SharpenEnabled"] = PostProcess_SharpenEnabled;
    j["PostProcess_SharpenIntensity"] = PostProcess_SharpenIntensity;

    j["PostProcess_PixelizeEnabled"] = PostProcess_PixelizeEnabled;
    j["PostProcess_PixelizeScale"] = PostProcess_PixelizeScale;
    j["PostProcess_PosterizeEnabled"] = PostProcess_PosterizeEnabled;
    j["PostProcess_PosterizeLevels"] = PostProcess_PosterizeLevels;
    j["PostProcess_OrderedDithering"] = PostProcess_OrderedDithering;

    j["PostProcess_LUTEnabled"] = PostProcess_LUTEnabled;
    j["PostProcess_LUTIntensity"] = PostProcess_LUTIntensity;
    j["PostProcess_LUTUUID"] = PostProcess_LUTUUID.IsValid() ? PostProcess_LUTUUID.ToString() : "";

    j["Fog_Enabled"] = Fog_Enabled;
    j["Fog_Color"] = { Fog_Color.r, Fog_Color.g, Fog_Color.b };
    j["Fog_Density"] = Fog_Density;
    j["Fog_Start"] = Fog_Start;
    j["Fog_End"] = Fog_End;
    j["Fog_Mode"] = Fog_Mode;

    j["VolumetricFog"] = VolumetricFog;
    j["VolumetricFog_HalfResolution"] = VolumetricFog_HalfResolution;
    j["VolumetricFog_Steps"] = VolumetricFog_Steps;
    j["VolumetricFog_Density"] = VolumetricFog_Density;
    j["VolumetricFog_Extinction"] = VolumetricFog_Extinction;
    j["VolumetricFog_Anisotropy"] = VolumetricFog_Anisotropy;
    j["VolumetricFog_MaxDistance"] = VolumetricFog_MaxDistance;
    j["VolumetricFog_HeightFalloff"] = VolumetricFog_HeightFalloff;
    j["VolumetricFog_BaseHeight"] = VolumetricFog_BaseHeight;
    j["VolumetricFog_Intensity"] = VolumetricFog_Intensity;
    j["VolumetricFog_AmbientIntensity"] = VolumetricFog_AmbientIntensity;
    j["VolumetricFog_Color"] = { VolumetricFog_Color.r, VolumetricFog_Color.g, VolumetricFog_Color.b };

    j["HDR"] = m_Skybox.GetHDRUUID().IsValid() ? m_Skybox.GetHDRUUID().ToString() : "";
    j["HDRPath"] = m_Skybox.GetPath().GetVirtualStr();
    j["HDROrigin"] = static_cast<int>(m_Skybox.GetPath().GetOrigin());

    return j;
}

void Environment::Deserialize(const json& j)
{
    if (j.contains("Sky_Mode"))
    {
        Sky_Mode = static_cast<SkyMode>(j["Sky_Mode"].get<int>());
    }
    else
    {
        bool hasLegacyHDR = (j.contains("HDR") && !j["HDR"].get<std::string>().empty()) ||
                            (j.contains("HDRPath") && !j["HDRPath"].get<std::string>().empty());
        Sky_Mode = hasLegacyHDR ? SkyMode::HDRI : SkyMode::DynamicSky;
    }

    if (j.contains("DynamicSky"))
        DynamicSky.Deserialize(j["DynamicSky"]);

    m_Skybox.SetSkyMode(Sky_Mode);
    if (Sky_Mode == SkyMode::DynamicSky)
    {
        DynamicSky_State = DynamicSky::ComputeState(DynamicSky, 0.0f);
        m_Skybox.InvalidateDynamicSkyIBL();
    }

    if (j.contains("Lighting_IBL"))
        Lighting_IBL = j["Lighting_IBL"];

    if (j.contains("Lighting_IBLIntensity"))
        Lighting_IBLIntensity = j["Lighting_IBLIntensity"];

    if (j.contains("Lighting_AmbientColor"))
    {
        auto& c = j["Lighting_AmbientColor"];
        Lighting_AmbientColor = glm::vec3(c[0], c[1], c[2]);
    }

    if (j.contains("Lighting_AmbientIntensity"))
        Lighting_AmbientIntensity = j["Lighting_AmbientIntensity"];

    if (j.contains("SSAO"))
        SSAO = j["SSAO"];
    if (j.contains("SSAO_HalfResolution"))
        SSAO_HalfResolution = j["SSAO_HalfResolution"];

    if (j.contains("SSAO_Radius"))
        SSAO_Radius = j["SSAO_Radius"];

    if (j.contains("SSAO_Bias"))
        SSAO_Bias = j["SSAO_Bias"];

    if (j.contains("SSAO_Intensity"))
        SSAO_Intensity = j["SSAO_Intensity"];

    if (j.contains("ContactShadows"))
        ContactShadows = j["ContactShadows"];
    if (j.contains("ContactShadows_HalfResolution"))
        ContactShadows_HalfResolution = j["ContactShadows_HalfResolution"];
    if (j.contains("ContactShadows_Distance"))
        ContactShadows_Distance = j["ContactShadows_Distance"];
    if (j.contains("ContactShadows_Thickness"))
        ContactShadows_Thickness = j["ContactShadows_Thickness"];
    if (j.contains("ContactShadows_Bias"))
        ContactShadows_Bias = j["ContactShadows_Bias"];
    if (j.contains("ContactShadows_Intensity"))
        ContactShadows_Intensity = j["ContactShadows_Intensity"];
    if (j.contains("ContactShadows_Steps"))
        ContactShadows_Steps = j["ContactShadows_Steps"];

    if (j.contains("SSR"))
        SSR = j["SSR"];
    if (j.contains("SSR_HalfResolution"))
        SSR_HalfResolution = j["SSR_HalfResolution"];
    if (j.contains("SSR_MaxSteps"))
        SSR_MaxSteps = j["SSR_MaxSteps"];
    if (j.contains("SSR_MaxDistance"))
        SSR_MaxDistance = j["SSR_MaxDistance"];
    if (j.contains("SSR_Thickness"))
        SSR_Thickness = j["SSR_Thickness"];
    if (j.contains("SSR_EdgeFade"))
        SSR_EdgeFade = j["SSR_EdgeFade"];
    if (j.contains("SSR_MaxRoughness"))
        SSR_MaxRoughness = j["SSR_MaxRoughness"];

    if (j.contains("SSGI"))
        SSGI = j["SSGI"];
    if (j.contains("SSGI_HalfResolution"))
        SSGI_HalfResolution = j["SSGI_HalfResolution"];
    if (j.contains("SSGI_Intensity"))
        SSGI_Intensity = j["SSGI_Intensity"];
    if (j.contains("SSGI_Radius"))
        SSGI_Radius = j["SSGI_Radius"];
    if (j.contains("SSGI_Steps"))
        SSGI_Steps = j["SSGI_Steps"];

    if (j.contains("Bloom"))
        Bloom = j["Bloom"];

    if (j.contains("Bloom_Intensity"))
        Bloom_Intensity = j["Bloom_Intensity"];
    else if (j.contains("Bloom_Intensity "))
        Bloom_Intensity = j["Bloom_Intensity "];

    if (j.contains("Bloom_Treshold"))
        Bloom_Treshold = j["Bloom_Treshold"];

    if (j.contains("Bloom_Knee"))
        Bloom_Knee = j["Bloom_Knee"];

    if (j.contains("LensFlare"))
        LensFlare = j["LensFlare"];
    if (j.contains("LensFlare_Intensity"))
        LensFlare_Intensity = j["LensFlare_Intensity"];
    if (j.contains("LensFlare_StarburstIntensity"))
        LensFlare_StarburstIntensity = j["LensFlare_StarburstIntensity"];
    if (j.contains("LensFlare_GhostIntensity"))
        LensFlare_GhostIntensity = j["LensFlare_GhostIntensity"];
    if (j.contains("LensFlare_GhostCount"))
        LensFlare_GhostCount = j["LensFlare_GhostCount"];
    if (j.contains("LensFlare_GhostSpacing"))
        LensFlare_GhostSpacing = j["LensFlare_GhostSpacing"];
    if (j.contains("LensFlare_HaloIntensity"))
        LensFlare_HaloIntensity = j["LensFlare_HaloIntensity"];
    if (j.contains("LensFlare_HaloRadius"))
        LensFlare_HaloRadius = j["LensFlare_HaloRadius"];
    if (j.contains("LensFlare_AnamorphicIntensity"))
        LensFlare_AnamorphicIntensity = j["LensFlare_AnamorphicIntensity"];
    if (j.contains("LensFlare_ChromaticDispersion"))
        LensFlare_ChromaticDispersion = j["LensFlare_ChromaticDispersion"];
    if (j.contains("LensFlare_FadeSpeed"))
        LensFlare_FadeSpeed = j["LensFlare_FadeSpeed"];
    if (j.contains("LensFlare_DirtEnabled"))
        LensFlare_DirtEnabled = j["LensFlare_DirtEnabled"];
    if (j.contains("LensFlare_DirtIntensity"))
        LensFlare_DirtIntensity = j["LensFlare_DirtIntensity"];
    if (j.contains("LensFlare_DirtUUID") && !j["LensFlare_DirtUUID"].get<std::string>().empty())
        LensFlare_DirtUUID = AssetUUID::FromString(j["LensFlare_DirtUUID"].get<std::string>());

    if (j.contains("MotionBlur"))
        MotionBlur = j["MotionBlur"];

    if (j.contains("MotionBlur_Intensity"))
        MotionBlur_Intensity = j["MotionBlur_Intensity"];

    if (j.contains("MotionBlur_Samples"))
        MotionBlur_Samples = j["MotionBlur_Samples"];

    if (j.contains("MotionBlur_MaxVelocity"))
        MotionBlur_MaxVelocity = j["MotionBlur_MaxVelocity"];

    if (j.contains("DoF"))
        DoF = j["DoF"];
    if (j.contains("DoF_FocusDistance"))
        DoF_FocusDistance = j["DoF_FocusDistance"];
    if (j.contains("DoF_FocusRange"))
        DoF_FocusRange = j["DoF_FocusRange"];
    if (j.contains("DoF_NearTransition"))
        DoF_NearTransition = j["DoF_NearTransition"];
    if (j.contains("DoF_FarTransition"))
        DoF_FarTransition = j["DoF_FarTransition"];
    if (j.contains("DoF_MaxBlurRadius"))
        DoF_MaxBlurRadius = j["DoF_MaxBlurRadius"];
    if (j.contains("DoF_AutoFocus"))
        DoF_AutoFocus = j["DoF_AutoFocus"];
    if (j.contains("DoF_AutoFocusSpeed"))
        DoF_AutoFocusSpeed = j["DoF_AutoFocusSpeed"];

    if (j.contains("PostProcess_TonemapMode"))
    {
        int mode = std::clamp(j["PostProcess_TonemapMode"].get<int>(), 0, static_cast<int>(TonemapMode::Reinhard));
        PostProcess_TonemapMode = static_cast<TonemapMode>(mode);
    }

    if (j.contains("PostProcess_Gamma"))
        PostProcess_Gamma = j["PostProcess_Gamma"];

    if (j.contains("PostProcess_Dithering"))
        PostProcess_Dithering = j["PostProcess_Dithering"];

    if (j.contains("PostProcess_Exposure"))
        PostProcess_Exposure = j["PostProcess_Exposure"];

    if (j.contains("PostProcess_AutoExposure"))
        PostProcess_AutoExposure = j["PostProcess_AutoExposure"];

    if (j.contains("PostProcess_AutoExposureMin"))
        PostProcess_AutoExposureMin = j["PostProcess_AutoExposureMin"];

    if (j.contains("PostProcess_AutoExposureMax"))
        PostProcess_AutoExposureMax = j["PostProcess_AutoExposureMax"];

    if (j.contains("PostProcess_AutoExposureSpeedUp"))
        PostProcess_AutoExposureSpeedUp = j["PostProcess_AutoExposureSpeedUp"];

    if (j.contains("PostProcess_AutoExposureSpeedDown"))
        PostProcess_AutoExposureSpeedDown = j["PostProcess_AutoExposureSpeedDown"];

    if (j.contains("PostProcess_AutoExposureTarget"))
        PostProcess_AutoExposureTarget = j["PostProcess_AutoExposureTarget"];

    if (j.contains("PostProcess_Temperature"))
        PostProcess_Temperature = j["PostProcess_Temperature"];

    if (j.contains("PostProcess_Tint"))
        PostProcess_Tint = j["PostProcess_Tint"];

    if (j.contains("PostProcess_ColorFilter") && j["PostProcess_ColorFilter"].is_array() && j["PostProcess_ColorFilter"].size() >= 3)
    {
        auto& cf = j["PostProcess_ColorFilter"];
        PostProcess_ColorFilter = glm::vec3(cf[0], cf[1], cf[2]);
    }

    if (j.contains("PostProcess_HueShift"))
        PostProcess_HueShift = j["PostProcess_HueShift"];

    if (j.contains("PostProcess_Brightness"))
        PostProcess_Brightness = j["PostProcess_Brightness"];

    if (j.contains("PostProcess_Contrast"))
        PostProcess_Contrast = j["PostProcess_Contrast"];

    if (j.contains("PostProcess_Saturation"))
        PostProcess_Saturation = j["PostProcess_Saturation"];

    if (j.contains("PostProcess_VignetteEnabled"))
        PostProcess_VignetteEnabled = j["PostProcess_VignetteEnabled"];

    if (j.contains("PostProcess_VignetteColor") && j["PostProcess_VignetteColor"].is_array() && j["PostProcess_VignetteColor"].size() >= 3)
    {
        auto& vc = j["PostProcess_VignetteColor"];
        PostProcess_VignetteColor = glm::vec3(vc[0], vc[1], vc[2]);
    }

    if (j.contains("PostProcess_VignetteIntensity"))
        PostProcess_VignetteIntensity = j["PostProcess_VignetteIntensity"];

    if (j.contains("PostProcess_VignetteSmoothness"))
        PostProcess_VignetteSmoothness = j["PostProcess_VignetteSmoothness"];

    if (j.contains("PostProcess_VignetteRoundness"))
        PostProcess_VignetteRoundness = j["PostProcess_VignetteRoundness"];

    if (j.contains("PostProcess_ChromaticAberrationEnabled"))
        PostProcess_ChromaticAberrationEnabled = j["PostProcess_ChromaticAberrationEnabled"];

    if (j.contains("PostProcess_ChromaticStrength"))
        PostProcess_ChromaticStrength = j["PostProcess_ChromaticStrength"];

    if (j.contains("PostProcess_FilmGrainEnabled"))
        PostProcess_FilmGrainEnabled = j["PostProcess_FilmGrainEnabled"];

    if (j.contains("PostProcess_FilmGrainIntensity"))
        PostProcess_FilmGrainIntensity = j["PostProcess_FilmGrainIntensity"];

    if (j.contains("PostProcess_FilmGrainResponse"))
        PostProcess_FilmGrainResponse = j["PostProcess_FilmGrainResponse"];

    if (j.contains("PostProcess_SharpenEnabled"))
        PostProcess_SharpenEnabled = j["PostProcess_SharpenEnabled"];

    if (j.contains("PostProcess_SharpenIntensity"))
        PostProcess_SharpenIntensity = j["PostProcess_SharpenIntensity"];

    if (j.contains("PostProcess_PixelizeEnabled"))
        PostProcess_PixelizeEnabled = j["PostProcess_PixelizeEnabled"];

    if (j.contains("PostProcess_PixelizeScale"))
        PostProcess_PixelizeScale = std::clamp(j["PostProcess_PixelizeScale"].get<int>(), 1, 32);

    if (j.contains("PostProcess_PosterizeEnabled"))
        PostProcess_PosterizeEnabled = j["PostProcess_PosterizeEnabled"];

    if (j.contains("PostProcess_PosterizeLevels"))
        PostProcess_PosterizeLevels = std::clamp(j["PostProcess_PosterizeLevels"].get<int>(), 2, 256);

    if (j.contains("PostProcess_OrderedDithering"))
        PostProcess_OrderedDithering = j["PostProcess_OrderedDithering"];

    if (j.contains("PostProcess_LUTEnabled"))
        PostProcess_LUTEnabled = j["PostProcess_LUTEnabled"];

    if (j.contains("PostProcess_LUTIntensity"))
        PostProcess_LUTIntensity = j["PostProcess_LUTIntensity"];

    if (j.contains("PostProcess_LUTUUID") && !j["PostProcess_LUTUUID"].get<std::string>().empty())
    {
        PostProcess_LUTUUID = AssetUUID::FromString(j["PostProcess_LUTUUID"].get<std::string>());
    }

    if (j.contains("Fog_Enabled"))
        Fog_Enabled = j["Fog_Enabled"];

    if (j.contains("Fog_Color"))
    {
        auto& fc = j["Fog_Color"];
        Fog_Color = glm::vec3(fc[0], fc[1], fc[2]);
    }

    if (j.contains("Fog_Density"))
        Fog_Density = j["Fog_Density"];

    if (j.contains("Fog_Start"))
        Fog_Start = j["Fog_Start"];

    if (j.contains("Fog_End"))
        Fog_End = j["Fog_End"];

    if (j.contains("Fog_Mode"))
        Fog_Mode = j["Fog_Mode"];

    if (j.contains("VolumetricFog"))
        VolumetricFog = j["VolumetricFog"];

    if (j.contains("VolumetricFog_HalfResolution"))
        VolumetricFog_HalfResolution = j["VolumetricFog_HalfResolution"];

    if (j.contains("VolumetricFog_Steps"))
        VolumetricFog_Steps = j["VolumetricFog_Steps"];

    if (j.contains("VolumetricFog_Density"))
        VolumetricFog_Density = j["VolumetricFog_Density"];

    if (j.contains("VolumetricFog_Extinction"))
        VolumetricFog_Extinction = j["VolumetricFog_Extinction"];

    if (j.contains("VolumetricFog_Anisotropy"))
        VolumetricFog_Anisotropy = j["VolumetricFog_Anisotropy"];

    if (j.contains("VolumetricFog_MaxDistance"))
        VolumetricFog_MaxDistance = j["VolumetricFog_MaxDistance"];

    if (j.contains("VolumetricFog_HeightFalloff"))
        VolumetricFog_HeightFalloff = j["VolumetricFog_HeightFalloff"];

    if (j.contains("VolumetricFog_BaseHeight"))
        VolumetricFog_BaseHeight = j["VolumetricFog_BaseHeight"];

    if (j.contains("VolumetricFog_Intensity"))
        VolumetricFog_Intensity = j["VolumetricFog_Intensity"];

    if (j.contains("VolumetricFog_AmbientIntensity"))
        VolumetricFog_AmbientIntensity = j["VolumetricFog_AmbientIntensity"];

    if (j.contains("VolumetricFog_Color"))
    {
        auto& fc = j["VolumetricFog_Color"];
        VolumetricFog_Color = glm::vec3(fc[0], fc[1], fc[2]);
    }

    if (j.contains("HDR") && !j["HDR"].get<std::string>().empty())
    {
        AssetUUID uuid = AssetUUID::FromString(j["HDR"].get<std::string>());
        if (uuid.IsValid())
        {
            m_Skybox.InitHDR(uuid);
        }
    }
    else if (j.contains("HDRPath"))
    {
        std::string pathStr = j["HDRPath"].get<std::string>();
        if (!pathStr.empty())
        {
            PathOrigin origin = PathOrigin::Project;
            if (j.contains("HDROrigin"))
                origin = static_cast<PathOrigin>(j["HDROrigin"].get<int>());

            Path p;
            if (origin == PathOrigin::EngineResource)
                p = Path::FromEngineResource(pathStr);
            else if (origin == PathOrigin::EditorResource)
                p = Path::FromEditorResource(pathStr);
            else
                p = Path::FromVirtual(pathStr);

            if (!p.Exists())
            {
                Path engineFallback = Path::FromEngineResource(pathStr);
                if (engineFallback.Exists())
                    p = engineFallback;
            }

            m_Skybox.InitHDR(p);
        }
    }
}

void Environment::UpdateDynamicSky(Scene& scene, float dt)
{
    if (Sky_Mode != SkyMode::DynamicSky)
        return;

    float nextElapsed = DynamicSky_State.elapsedTime + dt;
    if (scene.GetState() == SceneState::PLAY && DynamicSky.autoAdvanceTime && DynamicSky.dayLengthSeconds > 0.01f)
    {
        DynamicSky.timeOfDay = std::fmod(
            DynamicSky.timeOfDay + (24.0f / DynamicSky.dayLengthSeconds) * dt,
            24.0f
        );
    }

    DynamicSky_State = DynamicSky::ComputeState(DynamicSky, nextElapsed);

    if (DynamicSky.syncDirectionalLight)
    {
        auto lightView = scene.GetRegistry().view<DirectionalLightComponent, TransformComponent>();
        for (auto e : lightView)
        {
            if (!scene.IsEntityActive(e))
                continue;

            auto& light = lightView.get<DirectionalLightComponent>(e);
            auto& transform = lightView.get<TransformComponent>(e);
            light.color = DynamicSky_State.activeLightColor;
            light.intensity = DynamicSky_State.activeLightIntensity;

            glm::vec3 dir = glm::normalize(DynamicSky_State.activeLightDirection);
            glm::vec3 up = (std::abs(dir.y) > 0.99f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            transform.SetRotation(glm::quatLookAt(dir, up));
            break;
        }
    }

    if (DynamicSky.syncFogColor)
    {
        Fog_Color = DynamicSky_State.horizonFogColor;
        VolumetricFog_Color = DynamicSky_State.horizonFogColor;
    }
}