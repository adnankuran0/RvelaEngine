#include "rvelapch.h"
#include "RenderPipeline.h"
#include "Renderer/GPUMaterial.h"
#include <algorithm>
#include "GPUDebug.h"
#include "ReflectionProbeManager.h"
#include "TerrainCache.h"
#include "Scene/Components/TerrainComponent.h"
#include "Core/Profiler.h"
#include "Core/Engine.h"
#include "Core/ProjectManager.h"
#include "Renderer/Camera.h"
#include "RenderContext.h"
#include "Math/RvelaMath.h"
#include "Renderer/RenderTypes.h"
#include "Renderer/RenderPasses/LightingPass.h"
#include "Renderer/RenderPasses/SSSSSPass.h"
#include "Renderer/RenderPasses/SkyboxPass.h"
#include "Renderer/RenderPasses/ShadowPass.h"
#include "Renderer/RenderPasses/CompositePass.h"
#include "Renderer/RenderPasses/MaterialOutlinePass.h"
#include "Renderer/RenderPasses/BrightPass.h"
#include "Renderer/RenderPasses/BloomPass.h"
#include "Renderer/RenderPasses/LensFlarePass.h"
#include "Renderer/RenderPasses/MotionBlurPass.h"
#include "Renderer/RenderPasses/GeometryPass.h"
#include "Renderer/RenderPasses/VelocityPass.h"
#include "Renderer/RenderPasses/SSAOPass.h"
#include "Renderer/RenderPasses/ContactShadowPass.h"
#include "Renderer/RenderPasses/SSGIPass.h"
#include "Renderer/RenderPasses/SSRPass.h"
#include "Renderer/RenderPasses/DebugPass.h"
#include "Renderer/RenderPasses/TransparentPass.h"
#include "Renderer/RenderPasses/VolumetricFogPass.h"
#include "Renderer/RenderPasses/TAAPass.h"
#include "Renderer/RenderPasses/DoFPass.h"
#include "Renderer/RenderPasses/ParticlePass.h"
#include "Renderer/RenderPasses/DecalPass.h"
#include "Renderer/RenderPasses/OverdrawPass.h"
#include "Renderer/RenderPasses/DebugBufferPass.h"

using namespace rv;

void RenderFrame::SortCommands()
{
	std::sort(opaqueCommands.begin(), opaqueCommands.end(),
		[](const RenderCommand& a, const RenderCommand& b) { return a.sortKey < b.sortKey; });

	std::sort(skeletalOpaqueCommands.begin(), skeletalOpaqueCommands.end(),
		[](const SkeletalRenderCommand& a, const SkeletalRenderCommand& b) { return a.sortKey < b.sortKey; });

	std::sort(shadowOpaqueCommands.begin(), shadowOpaqueCommands.end(),
		[](const RenderCommand& a, const RenderCommand& b) { return a.sortKey < b.sortKey; });

	std::sort(shadowSkeletalOpaqueCommands.begin(), shadowSkeletalOpaqueCommands.end(),
		[](const SkeletalRenderCommand& a, const SkeletalRenderCommand& b) { return a.sortKey < b.sortKey; });

	std::stable_sort(transparentCommands.begin(), transparentCommands.end(),
		[](const RenderCommand& a, const RenderCommand& b) {
			const int rqA = a.material ? a.material->data.renderQueueOffset : 0;
			const int rqB = b.material ? b.material->data.renderQueueOffset : 0;
			if (rqA != rqB)
				return rqA < rqB;
			return a.distanceToCamera > b.distanceToCamera;
		});

	std::stable_sort(skeletalTransparentCommands.begin(), skeletalTransparentCommands.end(),
		[](const SkeletalRenderCommand& a, const SkeletalRenderCommand& b) {
			const int rqA = a.material ? a.material->data.renderQueueOffset : 0;
			const int rqB = b.material ? b.material->data.renderQueueOffset : 0;
			if (rqA != rqB)
				return rqA < rqB;
			return a.distanceToCamera > b.distanceToCamera;
		});

	std::sort(decalCommands.begin(), decalCommands.end(),
		[](const DecalRenderCommand& a, const DecalRenderCommand& b) {
			if (a.renderOrder != b.renderOrder)
				return a.renderOrder < b.renderOrder;
			return a.distanceToCamera > b.distanceToCamera;
		});
}

RenderPipeline::RenderPipeline()
{
	m_CameraUBO = std::make_unique<UniformBuffer>(sizeof(CameraUBOData), 0);
	m_LightUBO = std::make_unique<UniformBuffer>(sizeof(LightUBOData), 1);
	m_ReflectionProbeUBO = std::make_unique<UniformBuffer>(sizeof(GPUReflectionProbeUBO), 2);

	RV_GPU_OBJECT_LABEL(GL_BUFFER, m_CameraUBO->GetID(), "CameraUBO");
	RV_GPU_OBJECT_LABEL(GL_BUFFER, m_LightUBO->GetID(), "LightUBO");
	RV_GPU_OBJECT_LABEL(GL_BUFFER, m_ReflectionProbeUBO->GetID(), "ReflectionProbeUBO");

	PushRenderPass(std::make_unique<GeometryPass>());
	PushRenderPass(std::make_unique<VelocityPass>());
	PushRenderPass(std::make_unique<ShadowPass>());
	PushRenderPass(std::make_unique<SSAOPass>());
	PushRenderPass(std::make_unique<ContactShadowPass>());
	PushRenderPass(std::make_unique<LightingPass>());
	PushRenderPass(std::make_unique<SSSSSPass>());
	PushRenderPass(std::make_unique<SkyboxPass>());
	PushRenderPass(std::make_unique<DecalPass>());
	PushRenderPass(std::make_unique<SSGIPass>());
	PushRenderPass(std::make_unique<SSRPass>());
	PushRenderPass(std::make_unique<MaterialOutlinePass>());
	PushRenderPass(std::make_unique<ParticlePass>());
	PushRenderPass(std::make_unique<TransparentPass>());
	PushRenderPass(std::make_unique<VolumetricFogPass>());
	PushRenderPass(std::make_unique<TAAPass>());
	PushRenderPass(std::make_unique<DoFPass>());
	PushRenderPass(std::make_unique<BrightPass>());
	PushRenderPass(std::make_unique<BloomPass>());
	PushRenderPass(std::make_unique<LensFlarePass>());
	PushRenderPass(std::make_unique<MotionBlurPass>());
	PushRenderPass(std::make_unique<CompositePass>());
	PushRenderPass(std::make_unique<DebugPass>());
	PushRenderPass(std::make_unique<OverdrawPass>(this));
	PushRenderPass(std::make_unique<DebugBufferPass>(this));
}

void RenderPipeline::EnsureInitialized(const RenderContext& ctx)
{
	if (!isInitialized)
	{
		m_CurrentWidth = ctx.viewportWidth;
		m_CurrentHeight = ctx.viewportHeight;
		m_RenderFrame.instanceBuffer.Init();

		for (auto& [id, pass] : m_RenderPasses)
			pass->Init(ctx, m_RenderFrame);

		isInitialized = true;
	}
}

void RenderPipeline::OnResize(uint32_t width, uint32_t height)
{
	if (width == 0 || height == 0)
		return;

	if (width == m_CurrentWidth && height == m_CurrentHeight)
		return;

	m_CurrentWidth = width;
	m_CurrentHeight = height;

	for (auto& [id, pass] : m_RenderPasses)
	{
		pass->OnResize(width, height, m_RenderFrame);
	}
}

RenderPassHandle RenderPipeline::PushRenderPass(std::unique_ptr<RenderPass> pass)
{
	RenderPassHandle id = m_NextID++;
	if (isInitialized)
	{
		RenderContext ctx;
		ctx.viewportWidth = m_CurrentWidth;
		ctx.viewportHeight = m_CurrentHeight;
		pass->Init(ctx, m_RenderFrame);
	}
	m_RenderPasses.push_back({ id, std::move(pass) });
	return id;
}

RenderPass* RenderPipeline::GetRenderPass(RenderPassHandle id)
{
	for (auto& entry : m_RenderPasses)
	{
		if (entry.id == id)
			return entry.pass.get();
	}
	return nullptr;
}

void RenderPipeline::UploadCameraUBO(const RenderContext& ctx, bool applyJitter)
{
	if (!ctx.camera)
		return;

	bool useTAA = false;
	if (applyJitter)
	{
		if (auto project = ProjectManager::GetActiveProject())
			useTAA = (project->GetSettings().aaMode == AntiAliasingMode::TAA);
	}

	CameraUBOData camData;
	camData.view = ctx.camera->GetViewMatrix();
	camData.projection = ctx.camera->GetProjectionMatrix();

	if (useTAA && ctx.viewportWidth > 0 && ctx.viewportHeight > 0)
	{
		uint32_t sampleIdx = (ctx.camera->jitterIndex % 16) + 1;
		float jitterX = (rv::math::HaltonSequence(sampleIdx, 2) - 0.5f) * 2.0f / static_cast<float>(ctx.viewportWidth);
		float jitterY = (rv::math::HaltonSequence(sampleIdx, 3) - 0.5f) * 2.0f / static_cast<float>(ctx.viewportHeight);
		ctx.camera->jitterOffset = glm::vec2(jitterX, jitterY);
		Camera::ApplyProjectionJitter(camData.projection, ctx.camera->jitterOffset);
	}
	else if (applyJitter)
	{
		ctx.camera->jitterOffset = glm::vec2(0.0f);
	}

	camData.invView = glm::inverse(camData.view);
	camData.invProjection = glm::inverse(camData.projection);
	camData.camPos = ctx.camera->Position;
	camData.padding0 = 0.0f;
	camData.windowSize = glm::vec2(static_cast<float>(ctx.viewportWidth), static_cast<float>(ctx.viewportHeight));
	camData.nearPlane = ctx.camera->NearClip;
	camData.farPlane = ctx.camera->FarClip;

	m_CameraUBO->SetData(0, sizeof(CameraUBOData), &camData);
}

void RenderPipeline::UploadLightUBO(const RenderContext& ctx)
{
	LightUBOData lightData{};

	int filterMode = 0;
	int filterQuality = 1;
	if (auto project = ProjectManager::GetActiveProject())
	{
		const auto& settings = project->GetSettings();
		filterMode = static_cast<int>(settings.shadowFilterMode);
		filterQuality = static_cast<int>(settings.shadowFilterQuality);
	}
	lightData.shadowSettings = (filterMode & 0xFF) | ((filterQuality & 0xFF) << 8);

	if (ctx.directionalLight.has_value())
	{
		const auto& dir = ctx.directionalLight.value();
		lightData.hasDirLight = 1;
		lightData.dirLight.direction = glm::vec4(dir.direction, dir.castShadows ? 1.0f : 0.0f);
		lightData.dirLight.colorIntensity = glm::vec4(dir.color, dir.intensity);
		lightData.dirLight.shadowBias = dir.shadowBias;
		lightData.dirLight.blurRadius = dir.blurRadius;
		lightData.dirLight.normalBias = dir.normalBias;
		lightData.dirLight.cascadeCount = std::clamp(dir.cascadeCount, 1, MaxShadowCascades);
		for (int c = 0; c < MaxShadowCascades; ++c)
		{
			lightData.cascadeMatrices[c] = dir.cascadeMatrices[c];
		}
		lightData.cascadeSplits = glm::vec4(
			dir.cascadeSplits[0],
			dir.cascadeSplits[1],
			dir.cascadeSplits[2],
			dir.cascadeSplits[3]
		);
	}
	else
	{
		lightData.hasDirLight = 0;
	}

	int count = std::min(static_cast<int>(ctx.pointLights.size()), MaxPointLights);
	lightData.pointLightCount = count;

	for (int i = 0; i < count; ++i)
	{
		const auto& pl = ctx.pointLights[i];
		lightData.pointLights[i].position = glm::vec4(pl.position, pl.falloff);
		lightData.pointLights[i].colorIntensity = glm::vec4(pl.color, pl.intensity);
		lightData.pointLights[i].radius = pl.radius;
		lightData.pointLights[i].shadowBias = pl.shadowBias;
		lightData.pointLights[i].blurRadius = pl.blurRadius;
		lightData.pointLights[i].shadowIndex = pl.castShadows ? pl.shadowIndex : -1;
	}

	int spotCount = std::min(static_cast<int>(ctx.spotLights.size()), MaxSpotLights);
	lightData.spotLightCount = spotCount;

	for (int i = 0; i < spotCount; ++i)
	{
		const auto& sl = ctx.spotLights[i];
		lightData.spotLights[i].position = glm::vec4(sl.position, sl.radius);
		lightData.spotLights[i].direction = glm::vec4(sl.direction, sl.castShadows ? static_cast<float>(sl.shadowIndex) : -1.0f);
		lightData.spotLights[i].colorIntensity = glm::vec4(sl.color, sl.intensity);
		lightData.spotLights[i].cutoffs = glm::vec4(sl.innerCutoff, sl.outerCutoff, sl.shadowBias, sl.blurRadius);
		lightData.spotLights[i].lightSpaceMatrix = sl.lightSpaceMatrix;
	}

	m_LightUBO->SetData(0, sizeof(LightUBOData), &lightData);
}

void RenderPipeline::UpdateUBOs(const RenderContext& ctx)
{
	if (!ctx.camera)
		return;

	UploadCameraUBO(ctx, true);
	UploadLightUBO(ctx);

	GPUReflectionProbeUBO probeUbo{};
	if (ctx.scene)
	{
		ReflectionProbeManager::Get().PrepareProbes(*ctx.scene, probeUbo);
	}
	m_ReflectionProbeUBO->SetData(0, sizeof(GPUReflectionProbeUBO), &probeUbo);

	bool anyBendEnabled = false;
	for (const auto& cmd : m_RenderFrame.terrainCommands)
	{
		if (cmd.terrain && cmd.terrain->drawGrass && cmd.asset)
		{
			for (const auto& proto : cmd.asset->GetGrassPrototypes())
			{
				if (proto.enableBending)
				{
					anyBendEnabled = true;
					break;
				}
			}
			if (anyBendEnabled)
				break;
		}
	}
	TerrainCache::Get().UpdateFoliageInteractors(ctx.scene, ctx.camera->Position, anyBendEnabled, 1.8f);

	// TODO: environment UBO

}

void RenderPipeline::Execute(const RenderContext& ctx)
{
	if (ctx.viewportWidth > 0 && ctx.viewportHeight > 0 &&
		(ctx.viewportWidth != m_CurrentWidth || ctx.viewportHeight != m_CurrentHeight))
	{
		OnResize(ctx.viewportWidth, ctx.viewportHeight);
	}

	UpdateUBOs(ctx);
	m_RenderFrame.SortCommands();
	m_RenderFrame.stateCache.Reset();

	for (auto& [id, pass] : m_RenderPasses)
	{
		RV_GPU_DEBUG_GROUP(pass->GetName());
		RV_PROFILE_GPU(pass->GetName());
		RV_PROFILE_CPU(pass->GetName());
		m_RenderFrame.stateCache.Reset();
		pass->Execute(ctx, m_RenderFrame);

		if (pass->RequiresUnjitteredCameraAfter() && ctx.camera &&
			(ctx.camera->jitterOffset.x != 0.0f || ctx.camera->jitterOffset.y != 0.0f))
		{
			UploadCameraUBO(ctx, false);
		}
	}

	if (ctx.camera)
	{
		ctx.camera->prevViewProj = ctx.camera->GetProjectionMatrix() * ctx.camera->GetViewMatrix();
		ctx.camera->prevViewProjValid = true;
		ctx.camera->prevJitterOffset = ctx.camera->jitterOffset;
		ctx.camera->jitterIndex = (ctx.camera->jitterIndex + 1) % 16;
	}

	m_Stats = m_RenderFrame.stats;
	for (const auto& cmd : m_RenderFrame.terrainCommands)
	{
		if (cmd.lastDrawnPatchCount == 0)
			continue;

		constexpr uint32_t patchIndices = 32 * 32 * 6;
		m_Stats.drawCalls++;
		m_Stats.meshCount++;
		m_Stats.triangles += (patchIndices / 3) * cmd.lastDrawnPatchCount;
		m_Stats.vertices += patchIndices * cmd.lastDrawnPatchCount;
	}

	Profiler::Get().SetRenderStats(m_Stats);

	m_RenderFrame.Reset();
}
