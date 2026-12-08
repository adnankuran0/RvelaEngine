#include "editorpch.h"
#include "Scene/Components/TransformComponent.h"
#include "EnvironmentPanel.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include "glm/glm.hpp"
#include "EditorUtils.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Scene/Components/ReflectionProbeComponent.h"
#include "Renderer/ReflectionProbeManager.h"
#include <filesystem>

using namespace rv;

void EnvironmentPanel::Draw(Engine* engine)
{
    if (!m_IsOpen)
        return;
    ImGui::Begin("Environment", nullptr);

    auto& env = engine->GetActiveScene().GetEnvironment();

    if (ImGui::CollapsingHeader("Lighting"))
    {
        const char* skyModes[] = { "HDRI", "Dynamic Sky" };
        int currentSkyMode = static_cast<int>(env.Sky_Mode);
        if (ImGui::Combo("Sky Mode", &currentSkyMode, skyModes, IM_ARRAYSIZE(skyModes)))
        {
            env.Sky_Mode = static_cast<SkyMode>(currentSkyMode);
            env.GetSkybox().SetSkyMode(env.Sky_Mode);
            if (env.Sky_Mode == SkyMode::DynamicSky)
            {
                env.DynamicSky_State = DynamicSky::ComputeState(env.DynamicSky, env.DynamicSky_State.elapsedTime);
                env.GetSkybox().InvalidateDynamicSkyIBL();
            }
            engine->GetActiveScene().SetDirty(true);
        }

        if (env.Sky_Mode == SkyMode::HDRI)
        {
            std::string hdrDisplayName = "Skybox HDR (None)";
        AssetUUID currentUUID = env.GetSkybox().GetHDRUUID();
        if (currentUUID.IsValid())
        {
            std::string fileName = EditorUtils::GetAssetFileName(currentUUID);
            if (!fileName.empty())
            {
                hdrDisplayName = "HDR: " + fileName;
            }
            else if (env.GetSkybox().GetPath().IsValid())
            {
                std::string fn = env.GetSkybox().GetPath().GetFilename();
                std::string stem = std::filesystem::path(fn).stem().string();
                if (!AssetUUID::FromString(stem).IsValid())
                    hdrDisplayName = "HDR: " + fn;
                else
                    hdrDisplayName = "HDR: Skybox";
            }
            else
            {
                hdrDisplayName = "HDR: Skybox";
            }
        }
        else if (env.GetSkybox().GetPath().IsValid())
        {
            std::string fn = env.GetSkybox().GetPath().GetFilename();
            std::string stem = std::filesystem::path(fn).stem().string();
            if (!AssetUUID::FromString(stem).IsValid())
                hdrDisplayName = "HDR: " + fn;
            else
                hdrDisplayName = "HDR: Skybox";
        }

        bool hasHDR = currentUUID.IsValid() || env.GetSkybox().GetPath().IsValid();
        float clearBtnWidth = 24.0f;
        float slotWidth = hasHDR ? (ImGui::GetContentRegionAvail().x - clearBtnWidth - 6.0f) : -FLT_MIN;

        ImGui::Button(hdrDisplayName.c_str(), ImVec2(slotWidth, 24.0f));
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
            {
                std::string pathStr((const char*)payload->Data);
                AssetUUID uuid = AssetUUID::Invalid();

                if (pathStr.ends_with(".rtex"))
                {
                    uuid = AssetUUID::FromString(std::filesystem::path(pathStr).stem().string());
                }
                else if (pathStr.ends_with(".hdr"))
                {
                    uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
                    if (!uuid.IsValid())
                        uuid = AssetManager::Get().GetRegistry().GetUUID(pathStr);
                }

                if (uuid.IsValid())
                {
                    env.GetSkybox().InitHDR(uuid);
                    engine->GetActiveScene().SetDirty(true);
                }
                else if (pathStr.ends_with(".hdr"))
                {
                    Path absolutePath = Path::FromAbsolute(pathStr);
                    env.GetSkybox().InitHDR(absolutePath);
                    engine->GetActiveScene().SetDirty(true);
                }
            }
            ImGui::EndDragDropTarget();
        }

            if (hasHDR)
            {
                ImGui::SameLine();
                if (ImGui::Button("X##hdrClear", ImVec2(clearBtnWidth, 24.0f)))
                {
                    env.GetSkybox().ClearHDR();
                    engine->GetActiveScene().SetDirty(true);
                }
            }
        }
        else
        {
            auto& ds = env.DynamicSky;
            bool skyDirty = false;
            bool iblDirty = false;

            if (ImGui::TreeNodeEx("Time & Orbit", ImGuiTreeNodeFlags_DefaultOpen))
            {
                skyDirty |= ImGui::SliderFloat("Time of Day (h)", &ds.timeOfDay, 0.0f, 24.0f, "%.2f h");
                skyDirty |= ImGui::Checkbox("Auto Advance Time", &ds.autoAdvanceTime);
                if (ds.autoAdvanceTime)
                    skyDirty |= ImGui::DragFloat("Day Length (s)", &ds.dayLengthSeconds, 1.0f, 10.0f, 86400.0f, "%.0f s");
                skyDirty |= ImGui::SliderFloat("Sun Orbit Tilt", &ds.sunOrbitTilt, -60.0f, 60.0f, "%.1f deg");
                skyDirty |= ImGui::SliderFloat("Sun Azimuth", &ds.sunAzimuthOffset, -180.0f, 180.0f, "%.1f deg");
                skyDirty |= ImGui::SliderFloat("Moon Orbit Tilt", &ds.moonOrbitTilt, -60.0f, 60.0f, "%.1f deg");
                if (ImGui::SliderFloat("Moon Phase", &ds.moonPhase, 0.0f, 1.0f, "%.2f"))
                {
                    skyDirty = true;
                    iblDirty = true;
                }
                ImGui::TreePop();
            }

            if (ImGui::TreeNode("Atmosphere"))
            {
                iblDirty |= ImGui::SliderFloat("Rayleigh Strength", &ds.rayleighStrength, 0.0f, 3.0f, "%.2f");
                iblDirty |= ImGui::SliderFloat("Mie Strength", &ds.mieStrength, 0.0f, 4.0f, "%.2f");
                iblDirty |= ImGui::SliderFloat("Mie Anisotropy", &ds.mieAnisotropy, 0.0f, 0.98f, "%.2f");
                iblDirty |= ImGui::SliderFloat("Turbidity", &ds.turbidity, 0.1f, 5.0f, "%.2f");
                iblDirty |= ImGui::SliderFloat("Atmosphere Exposure", &ds.atmosphereExposure, 0.1f, 5.0f, "%.2f");
                iblDirty |= ImGui::ColorEdit3("Sky Tint", glm::value_ptr(ds.skyTint));
                iblDirty |= ImGui::ColorEdit3("Horizon Tint", glm::value_ptr(ds.horizonTint));
                iblDirty |= ImGui::ColorEdit3("Ground Color", glm::value_ptr(ds.groundColor));
                iblDirty |= ImGui::ColorEdit3("Night Tint", glm::value_ptr(ds.nightTint));
                ImGui::TreePop();
            }

            if (ImGui::TreeNode("Sun & Moon"))
            {
                skyDirty |= ImGui::SliderFloat("Sun Disk Size", &ds.sunDiskSize, 0.1f, 5.0f, "%.2f");
                iblDirty |= ImGui::SliderFloat("Sun Intensity", &ds.sunIntensity, 0.0f, 60.0f, "%.1f");
                iblDirty |= ImGui::ColorEdit3("Sun Color", glm::value_ptr(ds.sunColor));
                skyDirty |= ImGui::SliderFloat("Moon Disk Size", &ds.moonDiskSize, 0.1f, 5.0f, "%.2f");
                iblDirty |= ImGui::SliderFloat("Moon Intensity", &ds.moonIntensity, 0.0f, 15.0f, "%.2f");
                iblDirty |= ImGui::ColorEdit3("Moon Color", glm::value_ptr(ds.moonColor));
                skyDirty |= ImGui::SliderFloat("Moon Earthshine", &ds.moonEarthshine, 0.0f, 0.3f, "%.3f");
                ImGui::TreePop();
            }

            if (ImGui::TreeNode("Night Sky"))
            {
                skyDirty |= ImGui::SliderFloat("Star Intensity", &ds.starIntensity, 0.0f, 4.0f, "%.2f");
                skyDirty |= ImGui::SliderFloat("Star Twinkle Speed", &ds.starTwinkleSpeed, 0.0f, 5.0f, "%.2f");
                skyDirty |= ImGui::SliderFloat("Milky Way Intensity", &ds.milkyWayIntensity, 0.0f, 2.0f, "%.2f");
                ImGui::TreePop();
            }

            if (ImGui::TreeNode("Clouds"))
            {
                const char* cloudModes[] = { "None", "Procedural 2D", "Volumetric (Future)" };
                int currentCloudMode = static_cast<int>(ds.cloudMode);
                if (ImGui::Combo("Cloud Mode", &currentCloudMode, cloudModes, IM_ARRAYSIZE(cloudModes)))
                {
                    ds.cloudMode = static_cast<CloudMode>(currentCloudMode);
                    iblDirty = true;
                }

                if (ds.cloudMode == CloudMode::Volumetric)
                {
                    ImGui::TextDisabled("Volumetric clouds are planned; using clear sky fallback.");
                }
                else if (ds.cloudMode == CloudMode::Procedural2D)
                {
                    iblDirty |= ImGui::SliderFloat("Cumulus Coverage", &ds.cumulusCoverage, 0.0f, 1.0f, "%.2f");
                    iblDirty |= ImGui::SliderFloat("Cumulus Density", &ds.cumulusDensity, 0.0f, 2.0f, "%.2f");
                    skyDirty |= ImGui::SliderFloat("Cumulus Scale", &ds.cumulusScale, 0.2f, 4.0f, "%.2f");
                    skyDirty |= ImGui::SliderFloat("Cumulus Speed", &ds.cumulusSpeed, 0.0f, 0.1f, "%.4f");
                    iblDirty |= ImGui::SliderFloat("Cirrus Coverage", &ds.cirrusCoverage, 0.0f, 1.0f, "%.2f");
                    skyDirty |= ImGui::SliderFloat("Cirrus Scale", &ds.cirrusScale, 0.2f, 4.0f, "%.2f");
                    skyDirty |= ImGui::SliderFloat("Cirrus Speed", &ds.cirrusSpeed, 0.0f, 0.1f, "%.4f");
                    skyDirty |= ImGui::DragFloat2("Wind Direction", glm::value_ptr(ds.windDirection), 0.05f, -1.0f, 1.0f);
                    iblDirty |= ImGui::SliderFloat("Cloud Scattering", &ds.cloudScattering, 0.0f, 3.0f, "%.2f");
                }
                ImGui::TreePop();
            }

            if (ImGui::TreeNode("Scene Sync & IBL"))
            {
                skyDirty |= ImGui::Checkbox("Sync Directional Light", &ds.syncDirectionalLight);
                if (ds.syncDirectionalLight)
                {
                    skyDirty |= ImGui::SliderFloat("Sun Light Intensity", &ds.sunLightIntensity, 0.0f, 20.0f, "%.2f");
                    skyDirty |= ImGui::SliderFloat("Moon Light Intensity", &ds.moonLightIntensity, 0.0f, 5.0f, "%.2f");
                }
                skyDirty |= ImGui::Checkbox("Sync Fog Color", &ds.syncFogColor);
                skyDirty |= ImGui::SliderFloat("IBL Angle Threshold", &ds.iblUpdateAngleThresholdDeg, 0.1f, 15.0f, "%.1f deg");
                skyDirty |= ImGui::SliderFloat("IBL Min Interval", &ds.iblMinUpdateInterval, 0.0f, 2.0f, "%.2f s");
                if (ImGui::Button("Rebuild IBL Now"))
                {
                    env.GetSkybox().InvalidateDynamicSkyIBL();
                }
                ImGui::TreePop();
            }

            if (skyDirty || iblDirty)
            {
                env.DynamicSky_State = DynamicSky::ComputeState(ds, env.DynamicSky_State.elapsedTime);
                if (iblDirty)
                    env.GetSkybox().InvalidateDynamicSkyIBL();
                engine->GetActiveScene().SetDirty(true);
            }
        }

        bool* useIBL = &env.Lighting_IBL;
        ImGui::Checkbox("Use IBL", useIBL);

        if (*useIBL)
        {
            ImGui::SliderFloat("IBL Intensity", &env.Lighting_IBLIntensity, 0.0f, 5.0f, "%.1f");
        }
        else
        {
            ImGui::ColorEdit3("Ambient Color", glm::value_ptr(env.Lighting_AmbientColor));
            ImGui::SliderFloat("Ambient Intensity", &env.Lighting_AmbientIntensity, 0.0f, 5.0f, "%.1f");
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Static Shadows");
        ImGui::Separator();

        uint32_t staticLightCount = EditorUtils::GetStaticShadowLightCount(engine->GetActiveScene());
        std::string bakeBtnLabel = "Bake Static Shadows (" + std::to_string(staticLightCount) + ")";

        if (staticLightCount == 0)
        {
            ImGui::BeginDisabled();
        }

        if (ImGui::Button(bakeBtnLabel.c_str(), ImVec2(-FLT_MIN, 26.0f)))
        {
            uint32_t baked = EditorUtils::BakeStaticShadows(engine->GetActiveScene());
            LOG_INFO("Rebaked static shadows for {} lights", baked);
        }

        if (staticLightCount == 0)
            ImGui::EndDisabled();

        ImGui::Spacing();
        ImGui::TextDisabled("Reflection Probes");
        ImGui::Separator();

        auto& scene = engine->GetActiveScene();
        auto& reg = scene.GetRegistry();
        auto probeView = reg.view<TransformComponent, ReflectionProbeComponent>();
        uint32_t activeProbeCount = 0;
        for (auto e : probeView)
        {
            if (scene.IsEntityActive(e))
                activeProbeCount++;
        }

        std::string bakeProbesLabel = "Bake All Reflection Probes (" + std::to_string(activeProbeCount) + ")";

        if (activeProbeCount == 0)
        {
            ImGui::BeginDisabled();
        }

        if (ImGui::Button(bakeProbesLabel.c_str(), ImVec2(-FLT_MIN, 26.0f)))
        {
            uint32_t baked = EditorUtils::BakeAllReflectionProbes(scene);
            LOG_INFO("Rebaked all active reflection probes ({})", baked);
        }

        if (activeProbeCount == 0)
            ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("SSAO"))
    {
        ImGui::Checkbox("Use SSAO", &env.SSAO);
        if (env.SSAO)
        {
            ImGui::SliderFloat("Intensity##SSAO", &env.SSAO_Intensity, 0.0f, 10.0f);
            ImGui::SliderFloat("Radius##SSAO", &env.SSAO_Radius, 0.0f, 10.0f);
            ImGui::SliderFloat("Bias##SSAO", &env.SSAO_Bias, 0.0f, 0.1f);
        }
    }

    if (ImGui::CollapsingHeader("Contact Shadows"))
    {
        ImGui::Checkbox("Use Contact Shadows", &env.ContactShadows);
        if (env.ContactShadows)
        {
            ImGui::SliderFloat("Distance##ContactShadows", &env.ContactShadows_Distance, 0.01f, 2.0f, "%.2f m");
            ImGui::SliderFloat("Thickness##ContactShadows", &env.ContactShadows_Thickness, 0.001f, 0.5f, "%.3f m");
            ImGui::SliderFloat("Bias##ContactShadows", &env.ContactShadows_Bias, 0.0001f, 0.05f, "%.4f");
            ImGui::SliderFloat("Intensity##ContactShadows", &env.ContactShadows_Intensity, 0.0f, 2.0f, "%.2f");
        }
    }

    if (ImGui::CollapsingHeader("SSR"))
    {
        ImGui::Checkbox("Use SSR", &env.SSR);
        if (env.SSR)
        {
            ImGui::SliderFloat("Max Distance", &env.SSR_MaxDistance, 1.0f, 60.0f, "%.1f m");
            ImGui::SliderFloat("Thickness", &env.SSR_Thickness, 0.05f, 2.0f, "%.2f m");
            ImGui::SliderFloat("Edge Fade", &env.SSR_EdgeFade, 0.01f, 0.3f, "%.2f");
            ImGui::SliderFloat("Max Roughness", &env.SSR_MaxRoughness, 0.1f, 1.0f, "%.2f");
        }
    }

    if (ImGui::CollapsingHeader("SSGI"))
    {
        ImGui::Checkbox("Use SSGI", &env.SSGI);
        if (env.SSGI)
        {
            ImGui::SliderFloat("Intensity##SSGI", &env.SSGI_Intensity, 0.0f, 3.0f, "%.2f");
            ImGui::SliderFloat("Radius##SSGI", &env.SSGI_Radius, 0.5f, 10.0f, "%.1f m");
        }
    }

    if (ImGui::CollapsingHeader("Bloom"))
    {
        ImGui::Checkbox("Use Bloom", &env.Bloom);
        ImGui::SliderFloat("Intensity##Bloom", &env.Bloom_Intensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Treshold##Bloom", &env.Bloom_Treshold, 0.0f, 1.0f);
        ImGui::SliderFloat("Knee##Bloom", &env.Bloom_Knee, 0.0f, 1.0f);
    }

    if (ImGui::CollapsingHeader("Lens Flare"))
    {
        ImGui::Checkbox("Enable Lens Flare", &env.LensFlare);
        if (env.LensFlare)
        {
            ImGui::SliderFloat("Intensity##LensFlare", &env.LensFlare_Intensity, 0.0f, 5.0f, "%.2f");
            ImGui::SliderFloat("Starburst Intensity##LensFlare", &env.LensFlare_StarburstIntensity, 0.0f, 3.0f, "%.2f");
            ImGui::SliderFloat("Anamorphic Intensity##LensFlare", &env.LensFlare_AnamorphicIntensity, 0.0f, 3.0f, "%.2f");
            ImGui::SliderFloat("Ghost Intensity##LensFlare", &env.LensFlare_GhostIntensity, 0.0f, 3.0f, "%.2f");
            ImGui::SliderInt("Ghost Count##LensFlare", &env.LensFlare_GhostCount, 0, 10);
            ImGui::SliderFloat("Ghost Spacing##LensFlare", &env.LensFlare_GhostSpacing, 0.1f, 1.0f, "%.2f");
            ImGui::SliderFloat("Halo Intensity##LensFlare", &env.LensFlare_HaloIntensity, 0.0f, 3.0f, "%.2f");
            ImGui::SliderFloat("Halo Radius##LensFlare", &env.LensFlare_HaloRadius, 0.1f, 1.0f, "%.2f");
            ImGui::SliderFloat("Chromatic Dispersion##LensFlare", &env.LensFlare_ChromaticDispersion, 0.0f, 0.05f, "%.4f");
            ImGui::SliderFloat("Fade Speed##LensFlare", &env.LensFlare_FadeSpeed, 1.0f, 30.0f, "%.1f");

            ImGui::Separator();
            ImGui::Checkbox("Enable Lens Dirt", &env.LensFlare_DirtEnabled);
            if (env.LensFlare_DirtEnabled)
            {
                ImGui::SliderFloat("Dirt Intensity##LensFlare", &env.LensFlare_DirtIntensity, 0.0f, 5.0f, "%.2f");

                std::string dirtDisplayName = "Dirt Texture";
                if (env.LensFlare_DirtUUID.IsValid())
                {
                    std::string fileName = EditorUtils::GetAssetFileName(env.LensFlare_DirtUUID);
                    if (!fileName.empty())
                        dirtDisplayName = "Dirt: " + fileName;
                    else
                        dirtDisplayName = "Dirt: " + env.LensFlare_DirtUUID.ToString().substr(0, 8);
                }

                bool hasDirt = env.LensFlare_DirtUUID.IsValid();
                float clearBtnWidth = 24.0f;
                float slotWidth = hasDirt ? (ImGui::GetContentRegionAvail().x - clearBtnWidth - 6.0f) : -FLT_MIN;

                ImGui::Button(dirtDisplayName.c_str(), ImVec2(slotWidth, 24.0f));
                if (ImGui::BeginDragDropTarget())
                {
                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                    {
                        std::string pathStr((const char*)payload->Data);
                        AssetUUID uuid = AssetUUID::Invalid();

                        if (pathStr.ends_with(".rtex"))
                        {
                            uuid = AssetUUID::FromString(std::filesystem::path(pathStr).stem().string());
                        }
                        else
                        {
                            uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
                            if (!uuid.IsValid())
                                uuid = AssetManager::Get().GetRegistry().GetUUID(pathStr);
                        }

                        if (uuid.IsValid())
                        {
                            env.LensFlare_DirtUUID = uuid;
                            engine->GetActiveScene().SetDirty(true);
                        }
                    }
                    ImGui::EndDragDropTarget();
                }

                if (hasDirt)
                {
                    ImGui::SameLine();
                    if (ImGui::Button("X##lensDirtClear", ImVec2(clearBtnWidth, 24.0f)))
                    {
                        env.ClearLensFlareDirt();
                        engine->GetActiveScene().SetDirty(true);
                    }
                }
            }
        }
    }

    if (ImGui::CollapsingHeader("Motion Blur"))
    {
        ImGui::Checkbox("Use Motion Blur", &env.MotionBlur);
        if (env.MotionBlur)
        {
            ImGui::SliderFloat("Intensity##MotionBlur", &env.MotionBlur_Intensity, 0.0f, 2.0f, "%.2f");
            ImGui::SliderFloat("Max Velocity##MotionBlur", &env.MotionBlur_MaxVelocity, 0.005f, 0.15f, "%.3f");
        }
    }

    if (ImGui::CollapsingHeader("Fog"))
    {
        ImGui::Checkbox("Enable Fog", &env.Fog_Enabled);
        if (env.Fog_Enabled)
        {
            ImGui::ColorEdit3("Fog Color", glm::value_ptr(env.Fog_Color));
            
            const char* fogModes[] = { "Linear", "Exponential", "Exponential Squared" };
            ImGui::Combo("Mode", &env.Fog_Mode, fogModes, IM_ARRAYSIZE(fogModes));

            if (env.Fog_Mode == 0) // Linear
            {
                ImGui::DragFloat("Start Distance", &env.Fog_Start, 0.5f, 0.0f, 500.0f, "%.1f m");
                ImGui::DragFloat("End Distance", &env.Fog_End, 0.5f, 1.0f, 1000.0f, "%.1f m");
            }
            else // Exp / Exp2
            {
                ImGui::DragFloat("Density", &env.Fog_Density, 0.001f, 0.0001f, 0.2f, "%.4f");
                ImGui::DragFloat("Start Distance", &env.Fog_Start, 0.5f, 0.0f, 200.0f, "%.1f m");
            }
        }
    }

    if (ImGui::CollapsingHeader("Volumetric Fog"))
    {
        ImGui::Checkbox("Enable Volumetric Fog", &env.VolumetricFog);
        if (env.VolumetricFog)
        {
            ImGui::SliderFloat("Density##VolumetricFog", &env.VolumetricFog_Density, 0.0001f, 0.2f, "%.4f");
            ImGui::SliderFloat("Extinction##VolumetricFog", &env.VolumetricFog_Extinction, 0.0001f, 0.2f, "%.4f");
            ImGui::SliderFloat("Anisotropy (g)##VolumetricFog", &env.VolumetricFog_Anisotropy, -0.9f, 0.9f, "%.2f");
            ImGui::DragFloat("Max Distance##VolumetricFog", &env.VolumetricFog_MaxDistance, 0.5f, 1.0f, 300.0f, "%.1f m");
            ImGui::DragFloat("Height Falloff##VolumetricFog", &env.VolumetricFog_HeightFalloff, 0.001f, 0.0f, 1.0f, "%.3f");
            ImGui::DragFloat("Base Height##VolumetricFog", &env.VolumetricFog_BaseHeight, 0.1f, -100.0f, 100.0f, "%.1f m");
            ImGui::SliderFloat("Light Intensity##VolumetricFog", &env.VolumetricFog_Intensity, 0.0f, 5.0f, "%.2f");
            ImGui::SliderFloat("Ambient Intensity##VolumetricFog", &env.VolumetricFog_AmbientIntensity, 0.0f, 1.0f, "%.2f");
            ImGui::ColorEdit3("Color##VolumetricFog", glm::value_ptr(env.VolumetricFog_Color));
        }
    }

    if (ImGui::CollapsingHeader("Post Process"))
    {
        ImGui::Checkbox("Auto Exposure", &env.PostProcess_AutoExposure);
        if (env.PostProcess_AutoExposure)
        {
            ImGui::SliderFloat("Exposure Compensation", &env.PostProcess_Exposure, 0.0f, 10.0f);
            ImGui::SliderFloat("Min Exposure", &env.PostProcess_AutoExposureMin, 0.01f, 5.0f);
            ImGui::SliderFloat("Max Exposure", &env.PostProcess_AutoExposureMax, 0.5f, 20.0f);
            ImGui::SliderFloat("Speed Up", &env.PostProcess_AutoExposureSpeedUp, 0.1f, 10.0f);
            ImGui::SliderFloat("Speed Down", &env.PostProcess_AutoExposureSpeedDown, 0.1f, 10.0f);
            ImGui::SliderFloat("Target Luminance", &env.PostProcess_AutoExposureTarget, 0.01f, 1.0f);

            if (env.PostProcess_AutoExposureMin > env.PostProcess_AutoExposureMax)
                env.PostProcess_AutoExposureMax = env.PostProcess_AutoExposureMin;
        }
        else
        {
            ImGui::SliderFloat("Exposure", &env.PostProcess_Exposure, 0.0f, 10.0f);
        }
        ImGui::SliderFloat("Brightness", &env.PostProcess_Brightness, -1.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Contrast", &env.PostProcess_Contrast, 0.0f, 3.0f, "%.2f");
        ImGui::SliderFloat("Saturation", &env.PostProcess_Saturation, 0.0f, 3.0f, "%.2f");
        ImGui::SliderFloat("Chromatic Aberration", &env.PostProcess_ChromaticStrength, 0.001f, 0.1f);
        ImGui::SliderFloat("Vignette Intensity", &env.PostProcess_VignetteIntensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Vignette Smoothness", &env.PostProcess_VignetteSmoothness, 0.1f, 1.0f);

        ImGui::Separator();
        ImGui::TextUnformatted("Color Grading");
        ImGui::Checkbox("Enable LUT", &env.PostProcess_LUTEnabled);
        if (env.PostProcess_LUTEnabled)
        {
            ImGui::SliderFloat("LUT Contribution", &env.PostProcess_LUTIntensity, 0.0f, 1.0f, "%.2f");

            std::string lutDisplayName = "LUT Texture";
            if (env.PostProcess_LUTUUID.IsValid())
            {
                std::string fileName = EditorUtils::GetAssetFileName(env.PostProcess_LUTUUID);
                if (!fileName.empty())
                    lutDisplayName = "LUT: " + fileName;
                else
                    lutDisplayName = "LUT: " + env.PostProcess_LUTUUID.ToString().substr(0, 8);
            }

            bool hasLUT = env.PostProcess_LUTUUID.IsValid();
            float clearBtnWidth = 24.0f;
            float slotWidth = hasLUT ? (ImGui::GetContentRegionAvail().x - clearBtnWidth - 6.0f) : -FLT_MIN;

            ImGui::Button(lutDisplayName.c_str(), ImVec2(slotWidth, 24.0f));
            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                {
                    std::string pathStr((const char*)payload->Data);
                    AssetUUID uuid = AssetUUID::Invalid();

                    if (pathStr.ends_with(".rtex"))
                    {
                        uuid = AssetUUID::FromString(std::filesystem::path(pathStr).stem().string());
                    }
                    else
                    {
                        uuid = EditorUtils::ReadUUIDFromMeta(pathStr);
                        if (!uuid.IsValid())
                            uuid = AssetManager::Get().GetRegistry().GetUUID(pathStr);
                    }

                    if (uuid.IsValid())
                    {
                        env.PostProcess_LUTUUID = uuid;
                        engine->GetActiveScene().SetDirty(true);
                    }
                }
                ImGui::EndDragDropTarget();
            }

            if (hasLUT)
            {
                ImGui::SameLine();
                if (ImGui::Button("X##lutClear", ImVec2(clearBtnWidth, 24.0f)))
                {
                    env.ClearLUT();
                    engine->GetActiveScene().SetDirty(true);
                }
            }
        }
    }

    if ((ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows)) && GImGui && GImGui->ActiveIdHasBeenEditedThisFrame)
    {
        engine->GetActiveScene().SetDirty(true);
    }

    ImGui::End();
}