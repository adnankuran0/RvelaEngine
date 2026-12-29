#include "rvelapch.h"
#include "Renderer.h"
#include "VertexArray.h"
#include "VertexBuffer.h"
#include "BufferLayout.h"
#include "ScreenQuad.h"
#include "GPUResourceManager.h"
#include "Shader.h"
#include "ShaderCache.h"
#include "Core/Log.h"
#include "Core/Time.h"
#include "Input/Input.h"
#include "Core/Path.h"
#include "ShaderManager.h"
#include "ReflectionProbeManager.h"
#include "TerrainCache.h"

using namespace rv;

namespace {

ScreenQuad m_ScreenQuad;
VertexArray s_UnitCubeVAO;
VertexBuffer s_UnitCubeVBO;
std::unique_ptr<GPUResourceManager> s_ResourceManager;

}

GPUResourceManager& Renderer::GetResourceManager()
{
    if (!s_ResourceManager)
        s_ResourceManager = std::make_unique<GPUResourceManager>();
    return *s_ResourceManager;
}

void Renderer::Init(GLFWwindow* window)
{
    Renderer::activeWindow = window;

    ShaderCache::Get().Init();

    ShaderManager::Add(Shader("Geometry", ENGINE_PATH("Shaders\\geometry.glsl")));
    ShaderManager::Add(Shader("Geometry_Skeletal", ENGINE_PATH("Shaders\\geometry.glsl"), { "SKELETAL" }));

    ShaderManager::Add(Shader("PointShadow", ENGINE_PATH("Shaders\\pointShadow.glsl")));
    ShaderManager::Add(Shader("PointShadow_Skeletal", ENGINE_PATH("Shaders\\pointShadow.glsl"), { "SKELETAL" }));
    ShaderManager::Add(Shader("DirectionalShadow", ENGINE_PATH("Shaders\\directionalShadow.glsl")));
    ShaderManager::Add(Shader("DirectionalShadow_Skeletal", ENGINE_PATH("Shaders\\directionalShadow.glsl"), { "SKELETAL" }));

    ShaderManager::Add(Shader("PBR", ENGINE_PATH("Shaders\\pbr.glsl")));
    ShaderManager::Add(Shader("PBR_Skeletal", ENGINE_PATH("Shaders\\pbr.glsl"), { "SKELETAL" }));
    ShaderManager::Add(Shader("SSSSS", ENGINE_PATH("Shaders\\sssss.glsl")));

    ShaderManager::Add(Shader("EntityBuffer", ENGINE_PATH("Shaders\\entityBuffer.glsl")));
    ShaderManager::Add(Shader("EntityBuffer_Skeletal", ENGINE_PATH("Shaders\\entityBuffer.glsl"), { "SKELETAL" }));
    ShaderManager::Add(Shader("Mask", ENGINE_PATH("Shaders\\mask.glsl")));
    ShaderManager::Add(Shader("Mask_Skeletal", ENGINE_PATH("Shaders\\mask.glsl"), { "SKELETAL" }));

    ShaderManager::Add(Shader("Skybox", ENGINE_PATH("Shaders\\skybox.glsl")));
    ShaderManager::Add(Shader("DynamicSky", ENGINE_PATH("Shaders\\dynamicSky.glsl")));
    ShaderManager::Add(Shader("Bright", ENGINE_PATH("Shaders\\brightPass.glsl")));
    ShaderManager::Add(Shader("Downsample", ENGINE_PATH("Shaders\\downsample.glsl")));
    ShaderManager::Add(Shader("Upsample", ENGINE_PATH("Shaders\\upsample.glsl")));
    ShaderManager::Add(Shader("SSAO", ENGINE_PATH("Shaders\\ssao.glsl")));
    ShaderManager::Add(Shader("SSAOBlur", ENGINE_PATH("Shaders\\ssaoBlur.glsl")));
    ShaderManager::Add(Shader("ContactShadow", ENGINE_PATH("Shaders\\contactShadow.glsl")));
    ShaderManager::Add(Shader("ContactShadowBlur", ENGINE_PATH("Shaders\\contactShadowBlur.glsl")));
    ShaderManager::Add(Shader("SSGI", ENGINE_PATH("Shaders\\ssgi.glsl")));
    ShaderManager::Add(Shader("SSGIBlend", ENGINE_PATH("Shaders\\ssgiBlend.glsl")));
    ShaderManager::Add(Shader("SSR", ENGINE_PATH("Shaders\\ssr.glsl")));
    ShaderManager::Add(Shader("SSRBlend", ENGINE_PATH("Shaders\\ssrBlend.glsl")));
    ShaderManager::Add(Shader("VolumetricFogInject", ENGINE_PATH("Shaders\\volumetricFogInject.glsl")));
    ShaderManager::Add(Shader("VolumetricFogIntegrate", ENGINE_PATH("Shaders\\volumetricFogIntegrate.glsl")));
    ShaderManager::Add(Shader("VolumetricFogBlend", ENGINE_PATH("Shaders\\volumetricFogBlend.glsl")));
    ShaderManager::Add(Shader("MotionBlur", ENGINE_PATH("Shaders\\motionBlur.glsl")));
    ShaderManager::Add(Shader("Velocity", ENGINE_PATH("Shaders\\velocity.glsl")));
    ShaderManager::Add(Shader("TAA", ENGINE_PATH("Shaders\\taa.glsl")));
    ShaderManager::Add(Shader("DoFAutoFocus", ENGINE_PATH("Shaders\\dofAutoFocus.glsl")));
    ShaderManager::Add(Shader("BlendShapeMorph", ENGINE_PATH("Shaders\\blendshapeMorph.glsl")));
    ShaderManager::Add(Shader("DoFCoC", ENGINE_PATH("Shaders\\dofCoC.glsl")));
    ShaderManager::Add(Shader("DoFDownsample", ENGINE_PATH("Shaders\\dofDownsample.glsl")));
    ShaderManager::Add(Shader("DoFNearDilation", ENGINE_PATH("Shaders\\dofNearDilation.glsl")));
    ShaderManager::Add(Shader("DoFBokeh", ENGINE_PATH("Shaders\\dofBokeh.glsl")));
    ShaderManager::Add(Shader("DoFComposite", ENGINE_PATH("Shaders\\dofComposite.glsl")));
    ShaderManager::Add(Shader("DistanceFog", ENGINE_PATH("Shaders\\distanceFog.glsl")));
    ShaderManager::Add(Shader("TemporalAccumulate", ENGINE_PATH("Shaders\\temporalAccumulate.glsl")));
    ShaderManager::Add(Shader("LensFlareOcclusion", ENGINE_PATH("Shaders\\lensFlareOcclusion.glsl")));
    ShaderManager::Add(Shader("LensFlare", ENGINE_PATH("Shaders\\lensFlare.glsl")));
    ShaderManager::Add(Shader("AutoExposure", ENGINE_PATH("Shaders\\autoExposure.glsl")));
    ShaderManager::Add(Shader("Composite", ENGINE_PATH("Shaders\\composite.glsl")));
    ShaderManager::Add(Shader("FXAA", ENGINE_PATH("Shaders\\fxaa.glsl")));
    ShaderManager::Add(Shader("SMAAEdge_Low", ENGINE_PATH("Shaders\\smaaEdge.glsl"), { "SMAA_PRESET_LOW" }));
    ShaderManager::Add(Shader("SMAAEdge_Medium", ENGINE_PATH("Shaders\\smaaEdge.glsl"), { "SMAA_PRESET_MEDIUM" }));
    ShaderManager::Add(Shader("SMAAEdge_High", ENGINE_PATH("Shaders\\smaaEdge.glsl"), { "SMAA_PRESET_HIGH" }));
    ShaderManager::Add(Shader("SMAAEdge_Ultra", ENGINE_PATH("Shaders\\smaaEdge.glsl"), { "SMAA_PRESET_ULTRA" }));
    ShaderManager::Add(Shader("SMAABlend_Low", ENGINE_PATH("Shaders\\smaaBlend.glsl"), { "SMAA_PRESET_LOW" }));
    ShaderManager::Add(Shader("SMAABlend_Medium", ENGINE_PATH("Shaders\\smaaBlend.glsl"), { "SMAA_PRESET_MEDIUM" }));
    ShaderManager::Add(Shader("SMAABlend_High", ENGINE_PATH("Shaders\\smaaBlend.glsl"), { "SMAA_PRESET_HIGH" }));
    ShaderManager::Add(Shader("SMAABlend_Ultra", ENGINE_PATH("Shaders\\smaaBlend.glsl"), { "SMAA_PRESET_ULTRA" }));
    ShaderManager::Add(Shader("SMAANeighborhood", ENGINE_PATH("Shaders\\smaaNeighborhood.glsl")));
    ShaderManager::Add(Shader("Outline", ENGINE_PATH("Shaders\\outline.glsl")));
    ShaderManager::Add(Shader("MaterialMask", ENGINE_PATH("Shaders\\materialMask.glsl")));
    ShaderManager::Add(Shader("MaterialMask_Skeletal", ENGINE_PATH("Shaders\\materialMask.glsl"), { "SKELETAL" }));
    ShaderManager::Add(Shader("MaterialOutline", ENGINE_PATH("Shaders\\materialOutline.glsl")));
    ShaderManager::Add(Shader("ToCubemap", ENGINE_PATH("Shaders\\equirectangularToCubemap.glsl")));
    ShaderManager::Add(Shader("Irradiance", ENGINE_PATH("Shaders\\irradiance.glsl")));
    ShaderManager::Add(Shader("Prefilter", ENGINE_PATH("Shaders\\prefilter.glsl")));
    ShaderManager::Add(Shader("BRDF", ENGINE_PATH("Shaders\\brdf.glsl")));
    ShaderManager::Add(Shader("Line", ENGINE_PATH("Shaders\\line.glsl")));
    ShaderManager::Add(Shader("Particle", ENGINE_PATH("Shaders\\particle.glsl")));
    ShaderManager::Add(Shader("Decal", ENGINE_PATH("Shaders\\decal.glsl")));
    ShaderManager::Add(Shader("Gizmo", ENGINE_PATH("Shaders\\gizmo.glsl")));
    ShaderManager::Add(Shader("UI", ENGINE_PATH("Shaders\\ui.glsl")));
    ShaderManager::Add(Shader("DebugBuffer", ENGINE_PATH("Shaders\\debugBuffer.glsl")));
    ShaderManager::Add(Shader("Overdraw", ENGINE_PATH("Shaders\\overdraw.glsl")));
    ShaderManager::Add(Shader("Overdraw_Skeletal", ENGINE_PATH("Shaders\\overdraw.glsl"), { "SKELETAL" }));
    ShaderManager::Add(Shader("ProbeCapture", ENGINE_PATH("Shaders\\probeCapture.glsl")));
    ShaderManager::Add(Shader("TerrainLayerPack", ENGINE_PATH("Shaders\\terrainLayerPack.glsl")));
    ShaderManager::Add(Shader("TerrainSurfaceBake", ENGINE_PATH("Shaders\\terrainSurfaceBake.glsl")));
    ShaderManager::Add(Shader("ImpostorBake", ENGINE_PATH("Shaders\\impostorBake.glsl")));
    ShaderManager::Add(Shader("ImpostorGeometry", ENGINE_PATH("Shaders\\impostor.glsl")));
    ShaderManager::Add(Shader("ImpostorGeometryFast", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_IMPOSTOR_FAST" }));
    ShaderManager::Add(Shader("ImpostorGeometryParallax", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_IMPOSTOR_PLANE" }));
    ShaderManager::Add(Shader("ImpostorLightingFast", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_IMPOSTOR_FAST", "RV_IMPOSTOR_LIT" }));
    ShaderManager::Add(Shader("ImpostorLightingParallax", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_IMPOSTOR_PLANE", "RV_IMPOSTOR_LIT" }));
    ShaderManager::Add(Shader("ImpostorLighting", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_IMPOSTOR_LIT" }));
    ShaderManager::Add(Shader("ImpostorOverdraw", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_OVERDRAW" }));
    ShaderManager::Add(Shader("ImpostorOverdrawFast", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_IMPOSTOR_FAST", "RV_OVERDRAW" }));
    ShaderManager::Add(Shader("ImpostorOverdrawParallax", ENGINE_PATH("Shaders\\impostor.glsl"), { "RV_IMPOSTOR_PLANE", "RV_OVERDRAW" }));
    ShaderManager::Add(Shader("TerrainGeometry", ENGINE_PATH("Shaders\\terrainGeometry.glsl")));
    ShaderManager::Add(Shader("TerrainGeometry_EarlyZ", ENGINE_PATH("Shaders\\terrainGeometry.glsl"), { "NO_TERRAIN_HOLES" }));
    ShaderManager::Add(Shader("TerrainGeometry_Overdraw", ENGINE_PATH("Shaders\\terrainGeometry.glsl"), { "RV_OVERDRAW" }));
    ShaderManager::Add(Shader("TerrainPBR", ENGINE_PATH("Shaders\\terrainPBR.glsl")));
    ShaderManager::Add(Shader("TerrainToon", ENGINE_PATH("Shaders\\terrainPBR.glsl"), { "RV_TERRAIN_TOON" }));
    ShaderManager::Add(Shader("TerrainDeferredLighting", ENGINE_PATH("Shaders\\terrainDeferredLighting.glsl")));
    ShaderManager::Add(Shader("TerrainDeferredToon", ENGINE_PATH("Shaders\\terrainDeferredLighting.glsl"), { "RV_TERRAIN_TOON" }));
    ShaderManager::Add(Shader("TerrainDirectionalShadow", ENGINE_PATH("Shaders\\terrainDirectionalShadow.glsl")));
    ShaderManager::Add(Shader("TerrainDirectionalShadow_EarlyZ", ENGINE_PATH("Shaders\\terrainDirectionalShadow.glsl"), { "NO_TERRAIN_HOLES" }));
    ShaderManager::Add(Shader("TerrainPointShadow", ENGINE_PATH("Shaders\\terrainPointShadow.glsl")));
    ShaderManager::Add(Shader("TerrainMask", ENGINE_PATH("Shaders\\terrainMask.glsl")));
    ShaderManager::Add(Shader("HiZBuild", ENGINE_PATH("Shaders\\hizBuild.glsl")));
    ShaderManager::Add(Shader("GrassCull", ENGINE_PATH("Shaders\\grassCull.glsl")));
    ShaderManager::Add(Shader("GrassGeometry", ENGINE_PATH("Shaders\\grassGeometry.glsl")));
    ShaderManager::Add(Shader("GrassGeometry_Overdraw", ENGINE_PATH("Shaders\\grassGeometry.glsl"), { "RV_OVERDRAW" }));
    ShaderManager::Add(Shader("GrassPBR", ENGINE_PATH("Shaders\\grassPBR.glsl")));
    ShaderManager::Add(Shader("GrassShadow", ENGINE_PATH("Shaders\\grassShadow.glsl")));
    ShaderManager::Add(Shader("TreeInstancedGeometry", ENGINE_PATH("Shaders\\treeInstancedGeometry.glsl")));
    ShaderManager::Add(Shader("TreeInstancedGeometry_Overdraw", ENGINE_PATH("Shaders\\treeInstancedGeometry.glsl"), { "RV_OVERDRAW" }));
    ShaderManager::Add(Shader("TreeInstancedPBR", ENGINE_PATH("Shaders\\treeInstancedPBR.glsl")));
    ShaderManager::Add(Shader("TreeInstancedGeometryGround", ENGINE_PATH("Shaders\\treeInstancedGeometry.glsl"), { "RV_PROP_BLEND", "TERRAIN_GBUFFER_ONLY" }));
    ShaderManager::Add(Shader("TreeInstancedPBRGround", ENGINE_PATH("Shaders\\treeInstancedPBR.glsl"), { "RV_PROP_BLEND" }));
    ShaderManager::Add(Shader("TreeInstancedPBRAlbedo", ENGINE_PATH("Shaders\\treeInstancedPBR.glsl"), { "RV_PROP_BLEND", "RV_PROP_ALBEDO" }));
    ShaderManager::Add(Shader("TreeInstancedPBR_EarlyZ", ENGINE_PATH("Shaders\\treeInstancedPBR.glsl"), { "RV_TREE_EARLY_Z" }));
    ShaderManager::Add(Shader("TreeInstancedPBRGround_EarlyZ", ENGINE_PATH("Shaders\\treeInstancedPBR.glsl"), { "RV_TREE_EARLY_Z", "RV_PROP_BLEND" }));
    ShaderManager::Add(Shader("TreeInstancedPBRAlbedo_EarlyZ", ENGINE_PATH("Shaders\\treeInstancedPBR.glsl"), { "RV_TREE_EARLY_Z", "RV_PROP_BLEND", "RV_PROP_ALBEDO" }));
    ShaderManager::Add(Shader("TreeInstancedShadow", ENGINE_PATH("Shaders\\treeInstancedShadow.glsl")));
    ShaderManager::Add(Shader("TreeInstancedShadowOpaque", ENGINE_PATH("Shaders\\treeInstancedShadow.glsl"), { "OPAQUE_TREE_SHADOW" }));
    ShaderManager::Add(Shader("TreeInstancedPointShadow", ENGINE_PATH("Shaders\\treeInstancedShadow.glsl"), { "POINT_SHADOW" }));
    ReflectionProbeManager::Get().Init();

    m_ScreenQuad.Init();
    GetResourceManager().Init();
    TerrainCache::Get().Init();
}

void Renderer::StartFrame()
{
    GetResourceManager().ProcessUploadQueue();
    TerrainCache::Get().BeginFrame();

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    glClearColor(0.0, 0.0, 0.0, 1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

}

void Renderer::EndFrame()
{

}


void Renderer::Shutdown()
{
    s_UnitCubeVAO.Destroy();
    s_UnitCubeVBO.Destroy();
    TerrainCache::Get().Shutdown();
    ReflectionProbeManager::Get().Shutdown();
    ShaderCache::Get().Shutdown();
    if (s_ResourceManager)
    {
        s_ResourceManager->Shutdown();
        s_ResourceManager.reset();
    }
}

void Renderer::DrawFullScreenQuad()
{
    m_ScreenQuad.Draw();
}

void Renderer::DrawUnitCube()
{
    if (s_UnitCubeVAO.getID() == 0)
    {
        static constexpr float cubeVertices[] = {
            -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
             1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
            -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f,
             1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
            -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
            -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
             1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f,
             1.0f, -1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,
            -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f, -1.0f,
             1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
            -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,
             1.0f, -1.0f, -1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f
        };

        s_UnitCubeVAO.Init();
        s_UnitCubeVAO.Bind();
        s_UnitCubeVBO.Init(cubeVertices, sizeof(cubeVertices));
        s_UnitCubeVBO.Bind();

        BufferLayout layout;
        layout.BindVertexBuffer(s_UnitCubeVBO.getID());
        layout.Push<float>(3);
        s_UnitCubeVAO.SetBufferLayout(layout);
        s_UnitCubeVAO.Unbind();
    }

    s_UnitCubeVAO.Bind();
    glDrawArrays(GL_TRIANGLES, 0, 36);
    s_UnitCubeVAO.Unbind();
}

