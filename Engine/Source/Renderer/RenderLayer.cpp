#include "rvelapch.h"
#include "Scene/Components.h"
#include "RenderLayer.h"
#include "Core/Engine.h"
#include "Light.h"
#include "Scene/Systems/LightSystem.h"
#include "Scene/Systems/ParticleSystem.h"
#include "UI/UISystem.h"
#include "glm/gtx/norm.hpp"
#include "Asset/Types/ShaderAsset.h"
#include "Scene/Components/VisibilityRangeComponent.h"
#include "Renderer/TerrainCache.h"
#include "Renderer/Renderer.h"
#include "Renderer/Sampler.h"
#include <algorithm>

using namespace rv;

static bool EvaluateVisibilityRange(const VisibilityRangeComponent* vis, float dist, float& outFade)
{
	outFade = 1.0f;
	if (!vis)
		return true;

	// End check
	if (vis->end > 0.0f)
	{
		if (dist > vis->end)
			return false;

		if (vis->fade && vis->endMargin > 0.0f)
		{
			float fadeStart = std::max(0.0f, vis->end - vis->endMargin);
			if (dist > fadeStart)
			{
				outFade = std::clamp((vis->end - dist) / vis->endMargin, 0.0f, 1.0f);
			}
		}
	}

	// Begin check
	if (vis->begin > 0.0f)
	{
		float minVisibleDist = vis->begin;
		if (vis->fade && vis->beginMargin > 0.0f)
			minVisibleDist = std::max(0.0f, vis->begin - vis->beginMargin);

		if (dist < minVisibleDist)
			return false;

		if (vis->fade && vis->beginMargin > 0.0f && dist < vis->begin)
		{
			float beginFade = std::clamp((dist - (vis->begin - vis->beginMargin)) / vis->beginMargin, 0.0f, 1.0f);
			outFade = std::min(outFade, beginFade);
		}
	}

	return true;
}

static const SkeletonComponent* FindSkeletonInHierarchy(Scene* scene, entt::entity entity)
{
	auto& reg = scene->GetRegistry();

	if (reg.all_of<SkeletonComponent>(entity))
		return &reg.get<SkeletonComponent>(entity);

	entt::entity current = entity;
	while (reg.valid(current) && reg.all_of<SceneTreeComponent>(current))
	{
		const auto& tree = reg.get<SceneTreeComponent>(current);
		if (tree.parent == entt::null || !reg.valid(tree.parent))
			break;

		current = tree.parent;
		if (reg.all_of<SkeletonComponent>(current))
			return &reg.get<SkeletonComponent>(current);
	}

	return nullptr;
}

static const VisibilityRangeComponent* FindVisibilityRangeInHierarchy(Scene* scene, entt::entity entity, glm::vec3& inOutPivotPos)
{
	auto& reg = scene->GetRegistry();

	if (reg.all_of<VisibilityRangeComponent>(entity))
		return &reg.get<VisibilityRangeComponent>(entity);

	entt::entity current = entity;
	while (reg.valid(current) && reg.all_of<SceneTreeComponent>(current))
	{
		const auto& tree = reg.get<SceneTreeComponent>(current);
		if (tree.parent == entt::null || !reg.valid(tree.parent))
			break;

		current = tree.parent;
		if (reg.all_of<VisibilityRangeComponent>(current))
		{
			if (reg.all_of<TransformComponent>(current))
				inOutPivotPos = glm::vec3(reg.get<TransformComponent>(current).GetWorldMatrix()[3]);

			return &reg.get<VisibilityRangeComponent>(current);
		}
	}

	return nullptr;
}

void RenderLayer::OnRender()
{
	Scene& scene = m_Engine->GetActiveScene();
	Camera* camera = m_Engine->GetCamera();

	uint32_t renderW = 1920;
	uint32_t renderH = 1080;

	if (ProjectManager::IsProjectLoaded())
	{
		const auto& settings = ProjectManager::GetActiveProject()->GetSettings();
		if (m_TargetWidth > 0 && m_TargetHeight > 0)
		{
			renderW = m_TargetWidth;
			renderH = m_TargetHeight;
		}
		else if (settings.viewportWidth > 0 && settings.viewportHeight > 0)
		{
			renderW = settings.viewportWidth;
			renderH = settings.viewportHeight;
		}
	}
	else
	{
		if (m_TargetWidth > 0 && m_TargetHeight > 0)
		{
			renderW = m_TargetWidth;
			renderH = m_TargetHeight;
		}
	}

	m_Context.viewportWidth = renderW;
	m_Context.viewportHeight = renderH;
	m_Context.scene = &scene;
	m_Context.environment = &scene.GetEnvironment();
	m_Context.wireframe = m_Wireframe;

	m_RenderPipeline->EnsureInitialized(m_Context);

	if (camera)
	{
		camera->width = static_cast<int>(renderW);
		camera->height = static_cast<int>(renderH);

		LightSystem& lightSystem = scene.GetLightSystem();
		m_Context.Clear();
		m_Context.camera = camera;
		m_Context.pointLights = lightSystem.CollectPointLights();
		m_Context.spotLights = lightSystem.CollectSpotLights();
		m_Context.directionalLight = lightSystem.CollectDirectionalLight(camera);
		m_Context.viewportWidth = renderW;
		m_Context.viewportHeight = renderH;
		m_Context.scene = &scene;
		m_Context.environment = &scene.GetEnvironment();
		m_Context.wireframe = m_Wireframe;

		CollectRenderCommands(&scene);
		m_RenderPipeline->Execute(m_Context);
	}
	else
	{
		m_Context.Clear();
		GLuint finalFB = m_RenderPipeline->GetFinalFramebuffer();
		if (finalFB != 0)
		{
			glBindFramebuffer(GL_FRAMEBUFFER, finalFB);
			glViewport(0, 0, m_Context.viewportWidth, m_Context.viewportHeight);
			glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
			glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
		}
	}

	GLuint finalFB = m_RenderPipeline->GetFinalFramebuffer();
	GLuint depthTexture = m_RenderPipeline->GetDepthTexture();

	if (finalFB != 0)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, finalFB);
		glViewport(0, 0, m_Context.viewportWidth, m_Context.viewportHeight);

		if (depthTexture != 0)
		{
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexture, 0);
		}
	}

	scene.GetUISystem().Render(&scene, (float)m_Context.viewportWidth, (float)m_Context.viewportHeight, m_Context.camera);

	if (finalFB != 0)
	{
		if (depthTexture != 0)
		{
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}
}

void RenderLayer::CollectRenderCommands(Scene* scene)
{
	Camera* camera = m_Context.camera;
	glm::vec3 camPos = camera->Position;
	auto& resMgr = Renderer::GetResourceManager();

	auto computeMaterialKey = [](const MaterialComponent& matComp, entt::entity entity) -> uint64_t {
		if (!matComp.GetInstance().HasAnyOverride())
		{
			AssetUUID uuid = matComp.GetMaterialUUID();
			if (!uuid.IsValid())
				return 0ULL;
			return std::hash<AssetUUID>{}(uuid) & 0x7FFFFFFFFFFFFFFFULL;
		}
		return (static_cast<uint64_t>(static_cast<uint32_t>(entity)) | (1ULL << 63));
	};

	auto quantizeDepth = [](float distSq) -> uint16_t {
		float clamped = std::clamp(distSq * 0.25f, 0.0f, 65535.0f);
		return static_cast<uint16_t>(clamped);
	};

	auto view = scene->GetRegistry().view<TransformComponent, MeshComponent, MeshRendererComponent, MaterialComponent>(entt::exclude<ParticleEmitterComponent>);
	for (auto entity : view)
	{
		if (!scene->IsEntityActive(entity))
			continue;

		MeshComponent& meshComp = scene->GetComponent<MeshComponent>(entity);
		auto& meshRenderer = scene->GetComponent<MeshRendererComponent>(entity);
		if (meshComp.IsDirty() || meshRenderer.indexCount == 0)
		{
			meshRenderer.RecreateFromMesh(meshComp.GetMesh());
			meshComp.SetDirty(false);
		}
		if (!meshRenderer.gpuMesh || meshRenderer.indexCount == 0)
			continue;

		TransformComponent& transform = scene->GetComponent<TransformComponent>(entity);
		MaterialComponent& matComp = scene->GetComponent<MaterialComponent>(entity);

		auto gpuMat = resMgr.GetOrCompileMaterial(matComp.GetInstance(), computeMaterialKey(matComp, entity));
		if (!gpuMat)
			continue;

		RenderCommand cmd;
		cmd.entityId = static_cast<uint32_t>(entity);
		cmd.worldMatrix = transform.GetWorldMatrix();
		cmd.normalMatrix = transform.GetNormalMatrix();
		cmd.worldAABB = meshRenderer.worldAABB;
		cmd.mesh = meshRenderer.gpuMesh;
		cmd.material = gpuMat;

		bool isTransparent = (gpuMat->data.transparencyMode == TransparencyMode::Alpha);
		if (gpuMat->customShaderSet && gpuMat->customShaderSet->IsValid() && gpuMat->customShaderAsset)
		{
			if (gpuMat->customShaderAsset->renderModes.hasBlendMode || gpuMat->customShaderAsset->renderModes.depthDrawDisabled)
				isTransparent = true;
		}

		glm::vec3 objPos = glm::vec3(cmd.worldMatrix[3]);
		cmd.distanceToCamera = glm::length2(camPos - objPos);

		uint32_t chosenLOD = 0;
		uint32_t chosenIndexOffset = 0;
		uint32_t chosenIndexCount = meshRenderer.indexCount;

		if (meshRenderer.gpuMesh && !meshRenderer.gpuMesh->lods.empty())
		{
			const auto& lods = meshRenderer.gpuMesh->lods;
			if (meshRenderer.enableAutoLOD && lods.size() > 1)
			{
				glm::vec3 meshCenter = meshRenderer.worldAABB.IsValid() ? meshRenderer.worldAABB.Center() : objPos;
				float linearDist = std::max(glm::distance(camPos, meshCenter), 0.001f);
				float radius = meshRenderer.worldAABB.IsValid() ? std::max(glm::length(meshRenderer.worldAABB.Size()) * 0.5f, 0.001f) : 1.0f;

				float projFactor = 1.0f;
				if (camera->ProjectionType == Camera::Projection::Perspective)
					projFactor = 1.0f / (2.0f * std::tan(glm::radians(camera->FOV) * 0.5f));
				else
					projFactor = 1.0f / std::max(camera->OrthoSize, 0.001f);

				float combinedBias = std::max(camera->LODBias * meshRenderer.lodBias, 0.001f);
				float screenRatio = (camera->ProjectionType == Camera::Projection::Perspective)
					? (2.0f * radius / linearDist) * projFactor * combinedBias
					: (2.0f * radius) * projFactor * combinedBias;

				for (size_t i = 1; i < lods.size(); ++i)
				{
					if (screenRatio < lods[i].screenRatio)
						chosenLOD = static_cast<uint32_t>(i);
					else
						break;
				}
			}

			meshRenderer.currentLOD = chosenLOD;
			chosenIndexOffset = lods[chosenLOD].indexOffset;
			chosenIndexCount = lods[chosenLOD].indexCount;
		}

		cmd.lodIndex = chosenLOD;
		cmd.indexOffset = chosenIndexOffset;
		cmd.indexCount = chosenIndexCount;

		uint32_t shaderKey = (gpuMat->customShaderSet && gpuMat->customShaderSet->staticShader)
			? static_cast<uint32_t>(gpuMat->customShaderSet->staticShader->ID)
			: 0u;
		uint32_t meshKey = static_cast<uint32_t>(cmd.mesh->VAO.getID());
		cmd.sortKey = BuildRenderSortKey(shaderKey, gpuMat->sortId, meshKey, quantizeDepth(cmd.distanceToCamera));

		if (!isTransparent && meshRenderer.IsCastShadow())
		{
			RenderCommand shadowCmd = cmd;
			if (meshRenderer.gpuMesh && !meshRenderer.gpuMesh->lods.empty())
			{
				shadowCmd.lodIndex = 0;
				shadowCmd.indexOffset = meshRenderer.gpuMesh->lods[0].indexOffset;
				shadowCmd.indexCount = meshRenderer.gpuMesh->lods[0].indexCount;
			}
			else
			{
				shadowCmd.lodIndex = 0;
				shadowCmd.indexOffset = 0;
				shadowCmd.indexCount = meshRenderer.indexCount;
			}
			shadowCmd.visibilityFade = 1.0f;
			m_RenderPipeline->m_RenderFrame.shadowOpaqueCommands.push_back(shadowCmd);
		}

		if (camera && cmd.worldAABB.IsValid() && !camera->Intersects(cmd.worldAABB))
			continue;

		glm::vec3 visPivotPos = objPos;
		if (const auto* vis = FindVisibilityRangeInHierarchy(scene, entity, visPivotPos))
		{
			float linearDist = glm::distance(camPos, visPivotPos);
			if (!EvaluateVisibilityRange(vis, linearDist, cmd.visibilityFade))
				continue;
		}

		if (isTransparent)
			m_RenderPipeline->m_RenderFrame.transparentCommands.push_back(cmd);
		else
			m_RenderPipeline->m_RenderFrame.opaqueCommands.push_back(cmd);
	}

	auto skeletalView = scene->GetRegistry().view<TransformComponent, SkeletalMeshComponent, SkeletalMeshRendererComponent, MaterialComponent>(entt::exclude<ParticleEmitterComponent>);
	for (auto entity : skeletalView)
	{
		if (!scene->IsEntityActive(entity))
			continue;

		SkeletalMeshComponent& meshComp = scene->GetComponent<SkeletalMeshComponent>(entity);
		auto& skelRenderer = scene->GetComponent<SkeletalMeshRendererComponent>(entity);
		if (meshComp.IsDirty() || skelRenderer.indexCount == 0)
		{
			skelRenderer.RecreateFromMesh(meshComp.GetMesh());
			meshComp.SetDirty(false);
		}
		if (!skelRenderer.gpuMesh || skelRenderer.indexCount == 0)
			continue;

		TransformComponent& transform = scene->GetComponent<TransformComponent>(entity);
		MaterialComponent& matComp = scene->GetComponent<MaterialComponent>(entity);
		const SkeletonComponent* skeletonComp = FindSkeletonInHierarchy(scene, entity);
		if (!skeletonComp)
			continue;

		if (auto meshAsset = meshComp.GetMesh())
		{
			if (!skeletonComp->skinningPalette.empty())
			{
				AABB animatedAABB = meshAsset->CalculateAnimatedAABB(skeletonComp->skinningPalette);
				skelRenderer.worldAABB = animatedAABB.CalculateWorldAABB(transform.GetWorldMatrix());
			}
			else
			{
				skelRenderer.worldAABB = skelRenderer.localAABB.CalculateWorldAABB(transform.GetWorldMatrix());
			}
		}

		auto gpuMat = resMgr.GetOrCompileMaterial(matComp.GetInstance(), computeMaterialKey(matComp, entity));
		if (!gpuMat)
			continue;

		SkeletalRenderCommand cmd;
		cmd.entityId = static_cast<uint32_t>(entity);
		cmd.worldMatrix = transform.GetWorldMatrix();
		cmd.normalMatrix = transform.GetNormalMatrix();
		cmd.worldAABB = skelRenderer.worldAABB;
		cmd.mesh = skelRenderer.gpuMesh;
		cmd.material = gpuMat;
		cmd.boneMatrices = skeletonComp->skinningPalette.empty() ? nullptr : skeletonComp->skinningPalette.data();
		cmd.boneCount = static_cast<uint32_t>(skeletonComp->skinningPalette.size());
		cmd.skeletonSortId = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(skeletonComp) >> 4);

		bool isSkeletalTransparent = (gpuMat->data.transparencyMode == TransparencyMode::Alpha);
		if (gpuMat->customShaderSet && gpuMat->customShaderSet->IsValid() && gpuMat->customShaderAsset)
		{
			if (gpuMat->customShaderAsset->renderModes.hasBlendMode || gpuMat->customShaderAsset->renderModes.depthDrawDisabled)
				isSkeletalTransparent = true;
		}

		glm::vec3 objPos = glm::vec3(cmd.worldMatrix[3]);
		cmd.distanceToCamera = glm::length2(camPos - objPos);

		uint32_t shaderKey = (gpuMat->customShaderSet && gpuMat->customShaderSet->skeletalShader)
			? static_cast<uint32_t>(gpuMat->customShaderSet->skeletalShader->ID)
			: 0u;
		uint32_t meshKey = static_cast<uint32_t>(cmd.mesh->VAO.getID());
		cmd.sortKey = BuildRenderSortKey(shaderKey, gpuMat->sortId, meshKey, quantizeDepth(cmd.distanceToCamera));

		if (!isSkeletalTransparent && skelRenderer.IsCastShadow())
		{
			SkeletalRenderCommand shadowCmd = cmd;
			shadowCmd.visibilityFade = 1.0f;
			m_RenderPipeline->m_RenderFrame.shadowSkeletalOpaqueCommands.push_back(shadowCmd);
		}

		if (camera && cmd.worldAABB.IsValid() && !camera->Intersects(cmd.worldAABB))
			continue;

		glm::vec3 visPivotPos = objPos;
		if (const auto* vis = FindVisibilityRangeInHierarchy(scene, entity, visPivotPos))
		{
			float linearDist = glm::distance(camPos, visPivotPos);
			if (!EvaluateVisibilityRange(vis, linearDist, cmd.visibilityFade))
				continue;
		}

		if (isSkeletalTransparent)
			m_RenderPipeline->m_RenderFrame.skeletalTransparentCommands.push_back(cmd);
		else
			m_RenderPipeline->m_RenderFrame.skeletalOpaqueCommands.push_back(cmd);
	}

	const auto& particleBatches = scene->GetParticleSystem().GetBatches();
	for (const auto& batch : particleBatches)
	{
		if (scene->GetRegistry().all_of<MeshComponent, MeshRendererComponent, MaterialComponent>(batch.entity))
		{
			MeshComponent& meshComp = scene->GetComponent<MeshComponent>(batch.entity);
			MeshRendererComponent& meshRendererComp = scene->GetComponent<MeshRendererComponent>(batch.entity);
			MaterialComponent& matComp = scene->GetComponent<MaterialComponent>(batch.entity);

			auto mesh = meshComp.GetMesh();
			if (!mesh || !mesh->IsValid())
				continue;

			if (meshComp.IsDirty() || meshRendererComp.indexCount == 0)
			{
				meshRendererComp.RecreateFromMesh(mesh);
				meshComp.SetDirty(false);
			}

			if (meshRendererComp.indexCount == 0 || !meshRendererComp.gpuMesh)
				continue;

			auto gpuMat = resMgr.GetOrCompileMaterial(matComp.GetInstance(), computeMaterialKey(matComp, batch.entity));
			if (!gpuMat)
				continue;

			ParticleRenderCommand cmd;
			cmd.mesh = meshRendererComp.gpuMesh;
			cmd.material = gpuMat;
			cmd.instanceOffset = batch.instanceOffset;
			cmd.instanceCount = batch.instanceCount;
			cmd.localCoords = batch.localCoords;
			cmd.worldPosition = batch.worldPosition;
			cmd.indexCount = meshRendererComp.indexCount;
			cmd.distanceToCamera = glm::length2(camPos - batch.worldPosition);

			m_RenderPipeline->m_RenderFrame.particleCommands.push_back(cmd);
		}
	}

	std::sort(
		m_RenderPipeline->m_RenderFrame.particleCommands.begin(),
		m_RenderPipeline->m_RenderFrame.particleCommands.end(),
		[](const ParticleRenderCommand& a, const ParticleRenderCommand& b) {
			return a.distanceToCamera > b.distanceToCamera;
		}
	);

	auto decalView = scene->GetRegistry().view<TransformComponent, DecalComponent>();
	for (auto entity : decalView)
	{
		if (!scene->IsEntityActive(entity))
			continue;

		const auto& transform = scene->GetComponent<TransformComponent>(entity);
		auto& decal = scene->GetComponent<DecalComponent>(entity);

		if (!decal.worldAABB.IsValid())
			decal.worldAABB = decal.localAABB.CalculateWorldAABB(transform.GetWorldMatrix());

		if (camera && !camera->Intersects(decal.worldAABB))
			continue;

		DecalRenderCommand cmd;
		cmd.entityId = static_cast<uint32_t>(entity);
		cmd.worldMatrix = transform.GetWorldMatrix();
		cmd.invWorldMatrix = glm::inverse(cmd.worldMatrix);
		cmd.color = decal.color;
		cmd.opacity = decal.opacity;
		cmd.angleCutoff = decal.angleCutoff;
		cmd.lit = decal.lit;
		cmd.receiveShadows = decal.receiveShadows;
		cmd.upperFade = decal.upperFade;
		cmd.lowerFade = decal.lowerFade;
		cmd.distanceFade = decal.distanceFade;
		cmd.fadeStart = decal.fadeStart;
		cmd.fadeEnd = decal.fadeEnd;
		cmd.renderOrder = decal.renderOrder;
		cmd.distanceToCamera = glm::length2(camPos - transform.GetWorldPosition());
		cmd.worldAABB = decal.worldAABB;
		cmd.normalStrength = decal.normalStrength;
		cmd.roughness = decal.roughness;
		cmd.metallic = decal.metallic;

		SamplerDesc samplerDesc;
		samplerDesc.filter = decal.textureFilter;
		samplerDesc.repeat = TextureWrap::ClampToEdge;
		cmd.samplerID = SamplerCache::Get().GetOrCreate(samplerDesc.Resolve());

		if (decal.textureUUID.IsValid())
		{
			const Texture& tex = resMgr.GetTextureOrRequestAsync(decal.textureUUID);
			cmd.textureID = tex.GetID();
			cmd.hasTexture = (cmd.textureID != 0);
		}
		if (decal.normalMapUUID.IsValid())
		{
			const Texture& tex = resMgr.GetTextureOrRequestAsync(decal.normalMapUUID);
			cmd.normalTextureID = tex.GetID();
			cmd.hasNormalMap = (cmd.normalTextureID != 0);
		}
		if (decal.roughnessMapUUID.IsValid())
		{
			const Texture& tex = resMgr.GetTextureOrRequestAsync(decal.roughnessMapUUID);
			cmd.roughnessTextureID = tex.GetID();
			cmd.hasRoughnessMap = (cmd.roughnessTextureID != 0);
		}

		m_RenderPipeline->m_RenderFrame.decalCommands.push_back(cmd);
	}

	auto terrainView = scene->GetRegistry().view<TransformComponent, TerrainComponent>();
	for (auto entity : terrainView)
	{
		if (!scene->IsEntityActive(entity))
			continue;

		const auto& transform = scene->GetComponent<TransformComponent>(entity);
		const auto& terrain = scene->GetComponent<TerrainComponent>(entity);
		Ref<TerrainAsset> asset = terrain.GetTerrainAsset();
		if (!asset || !asset->IsValid())
			continue;

		TerrainGPUData* terrainGPU = TerrainCache::Get().PrepareTerrain(asset);
		if (!terrainGPU)
			continue;

		if (camera)
			TerrainCache::Get().DispatchGrassForCamera(*terrainGPU, *asset, transform, terrain, *camera);

		TerrainRenderCommand cmd;
		cmd.entityId = static_cast<uint32_t>(entity);
		cmd.worldMatrix = transform.GetWorldMatrix();
		cmd.transform = &transform;
		cmd.terrain = &terrain;
		cmd.asset = asset;
		cmd.worldAABB = terrain.CalculateWorldAABB(transform);
		cmd.distanceToCamera = glm::length2(camPos - transform.GetWorldPosition());

		m_RenderPipeline->m_RenderFrame.terrainCommands.push_back(std::move(cmd));
	}
}

