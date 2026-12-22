#include "rvelapch.h"
#include "Animation/AnimationSystem.h"
#include "Animation/BonePropertyTrack.h"
#include "Animation/SpringBoneSolver.h"
#include "Animation/IKSolver.h"
#include "Scene/Components/SpringBoneComponent.h"
#include "Scene/Components/IKComponent.h"
#include "Scene/Components/BoneAttachmentComponent.h"
#include "Physics/PhysicsSystem.h"
#include "Asset/AssetManager.h"
#include "Scene/Components/AnimatorComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/SkeletalMeshRendererComponent.h"
#include "Scene/Scene.h"
#include <glm/gtx/transform.hpp>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace rv {

namespace {

void UpdateAttachedBounds(entt::registry& reg, entt::entity entity, const glm::mat4& worldMatrix)
{
    if (auto* mr = reg.try_get<MeshRendererComponent>(entity))
    {
        if (mr->localAABB.IsValid())
            mr->worldAABB = mr->localAABB.CalculateWorldAABB(worldMatrix);
    }
    if (auto* smr = reg.try_get<SkeletalMeshRendererComponent>(entity))
    {
        if (smr->localAABB.IsValid())
            smr->worldAABB = smr->localAABB.CalculateWorldAABB(worldMatrix);
    }
}

void PropagateWorldMatrixToChildren(entt::registry& reg, entt::entity entity, const glm::mat4& parentWorld)
{
    auto* tree = reg.try_get<SceneTreeComponent>(entity);
    if (!tree)
        return;

    for (entt::entity child : tree->children)
    {
        if (!reg.valid(child))
            continue;
        if (auto* childTc = reg.try_get<TransformComponent>(child))
        {
            glm::mat4 childWorld = parentWorld * childTc->GetLocalMatrix();
            childTc->SetWorldMatrix(childWorld);
            UpdateAttachedBounds(reg, child, childWorld);
            PropagateWorldMatrixToChildren(reg, child, childWorld);
        }
        else
        {
            PropagateWorldMatrixToChildren(reg, child, parentWorld);
        }
    }
}

struct PlaybackStepResult
{
    bool looped = false;
    bool finished = false;
    float effectiveDt = 0.0f;
};

PlaybackStepResult AdvanceClipTime(
    float& time,
    float& direction,
    float dt,
    float playbackSpeed,
    float duration,
    Animation::LoopMode loopMode)
{
    PlaybackStepResult result;
    result.effectiveDt = dt * playbackSpeed * direction;
    time += result.effectiveDt;

    if (loopMode == Animation::LoopMode::LINEAR)
    {
        if (time >= duration)
        {
            result.looped = true;
            time = std::fmod(time, duration);
        }
        else if (time < 0.0f)
        {
            result.looped = true;
            time = duration + std::fmod(time, duration);
            if (time >= duration)
                time = 0.0f;
        }
    }
    else if (loopMode == Animation::LoopMode::PINGPONG)
    {
        if (result.effectiveDt > 0.0f && time >= duration)
        {
            time = duration - std::fmod(time - duration, duration);
            direction = -direction;
            result.looped = true;
        }
        else if (result.effectiveDt < 0.0f && time <= 0.0f)
        {
            time = std::fmod(-time, duration);
            direction = -direction;
            result.looped = true;
        }
        time = std::clamp(time, 0.0f, duration);
    }
    else
    {
        if (time >= duration || (result.effectiveDt < 0.0f && time <= 0.0f))
        {
            time = std::clamp(time, 0.0f, duration);
            result.finished = true;
        }
    }

    return result;
}

void DispatchClipEvents(
    entt::entity entity,
    const std::string& clipName,
    const Animation::AnimationClip& clip,
    float prevTime,
    float rawCurrTime,
    float wrappedTime,
    const PlaybackStepResult& step,
    std::vector<Animation::AnimationDispatchEvent>& queue)
{
    if (step.looped)
    {
        queue.push_back({ entity, Animation::EventType::Looped, clipName, "", "" });
    }

    if (!clip.eventTrack.empty())
    {
        for (const auto& ev : clip.eventTrack)
        {
            bool triggered = false;

            if (!step.looped)
            {
                if (step.effectiveDt >= 0.0f)
                    triggered = ev.time > prevTime && ev.time <= rawCurrTime;
                else
                    triggered = ev.time < prevTime && ev.time >= rawCurrTime;
            }
            else
            {
                if (step.effectiveDt >= 0.0f)
                    triggered = ev.time > prevTime || ev.time <= wrappedTime;
                else
                    triggered = ev.time < prevTime || ev.time >= wrappedTime;
            }

            if (triggered)
            {
                queue.push_back({
                    entity,
                    Animation::EventType::Triggered,
                    clipName,
                    ev.name,
                    ev.parameter
                });
            }
        }
    }

    if (step.finished)
    {
        queue.push_back({ entity, Animation::EventType::Finished, clipName, "", "" });
    }
}

void BlendBonePoses(
    const std::vector<glm::vec3>& fromPos,
    const std::vector<glm::quat>& fromRot,
    const std::vector<glm::vec3>& fromScale,
    const std::vector<glm::vec3>& toPos,
    const std::vector<glm::quat>& toRot,
    const std::vector<glm::vec3>& toScale,
    float alpha,
    SkeletonComponent& skel)
{
    size_t boneCount = skel.localPositions.size();
    if (boneCount == 0 || fromPos.size() != boneCount || toPos.size() != boneCount)
        return;

    for (size_t i = 0; i < boneCount; ++i)
    {
        skel.localPositions[i] = glm::mix(fromPos[i], toPos[i], alpha);
        skel.localRotations[i] = glm::slerp(fromRot[i], toRot[i], alpha);
        skel.localScales[i] = glm::mix(fromScale[i], toScale[i], alpha);
    }
}

}

void AnimationSystem::OnStart()
{
    m_BoneIndexCache.clear();
    m_PathCache.clear();

    auto view = m_Scene.GetRegistry().view<AnimatorComponent>();
    for (auto entity : view)
    {
        if (!m_Scene.IsEntityActive(entity))
            continue;

        auto& animator = view.get<AnimatorComponent>(entity);
        if (animator.autoplay)
            animator.Play();
    }
}

entt::entity AnimationSystem::ResolveAnimPath(entt::entity root, const std::string& path)
{
    if (path.empty()) return root;

    entt::entity current = root;
    std::istringstream stream(path);
    std::string childName;
    auto& reg = m_Scene.GetRegistry();

    while (std::getline(stream, childName, '/'))
    {
        if (!reg.valid(current) || !reg.any_of<SceneTreeComponent>(current))
            return entt::null;

        auto& tree = reg.get<SceneTreeComponent>(current);
        bool found = false;

        for (auto child : tree.children)
        {
            if (reg.valid(child) && reg.any_of<TagComponent>(child))
            {
                if (reg.get<TagComponent>(child).tag == childName)
                {
                    current = child;
                    found = true;
                    break;
                }
            }
        }

        if (!found) return entt::null;
    }

    return current;
}

entt::entity AnimationSystem::ResolveAnimPathCached(entt::entity root, const std::string& path)
{
    if (path.empty())
        return root;

    auto& entityCache = m_PathCache[root];
    if (auto it = entityCache.find(path); it != entityCache.end())
    {
        if (m_Scene.GetRegistry().valid(it->second))
            return it->second;
    }

    entt::entity resolved = ResolveAnimPath(root, path);
    if (resolved != entt::null)
        entityCache[path] = resolved;
    return resolved;
}

const std::vector<int32_t>* AnimationSystem::GetOrBuildBoneCache(
    const Animation::AnimationClip& clip,
    const SkeletonComponent& skel)
{
    AssetUUID skelID = skel.GetSkeletonID();
    if (!skelID.IsValid())
        return nullptr;

    ClipSkeletonKey key{ &clip, skelID };
    if (auto it = m_BoneIndexCache.find(key); it != m_BoneIndexCache.end())
        return &it->second;

    auto skeletonAsset = AssetManager::Get().GetAsset<SkeletonAsset>(skelID);
    if (!skeletonAsset || !skeletonAsset->IsValid())
        return nullptr;

    std::vector<int32_t> indices(clip.propertyTracks.size(), -1);
    for (size_t i = 0; i < clip.propertyTracks.size(); ++i)
    {
        const auto& track = clip.propertyTracks[i];
        if (!track) continue;

        auto type = track->GetType();
        if (type == Animation::PropertyType::BoneVec3 || type == Animation::PropertyType::BoneQuat)
        {
            indices[i] = skeletonAsset->FindBoneIndex(track->targetPath);
        }
    }

    auto [inserted, _] = m_BoneIndexCache.emplace(key, std::move(indices));
    return &inserted->second;
}

const RetargetPlan* AnimationSystem::GetOrBuildRetargetPlan(
    const Animation::AnimationClip& clip,
    const SkeletonComponent& skel)
{
    if (!clip.sourceSkeletonUUID.IsValid())
        return nullptr;

    AssetUUID dstSkelID = skel.GetSkeletonID();
    if (!dstSkelID.IsValid() || clip.sourceSkeletonUUID == dstSkelID)
        return nullptr;

    ClipSkeletonKey key{ &clip, dstSkelID };
    if (auto it = m_RetargetCache.find(key); it != m_RetargetCache.end())
        return it->second.valid ? &it->second : nullptr;

    auto srcSkeleton = AssetManager::Get().GetAsset<SkeletonAsset>(clip.sourceSkeletonUUID);
    auto dstSkeleton = AssetManager::Get().GetAsset<SkeletonAsset>(dstSkelID);

    RetargetPlan plan;
    AnimationRetargeter::BuildPlan(clip, srcSkeleton, dstSkeleton, plan);

    auto [inserted, _] = m_RetargetCache.emplace(key, std::move(plan));
    return inserted->second.valid ? &inserted->second : nullptr;
}

void AnimationSystem::SampleClipPose(
    const Animation::AnimationClip& clip,
    float sampleTime,
    const SkeletonComponent* skel,
    PoseBuffer& outPose)
{
    outPose.hasPosition = !clip.positionTrack.keyframes.empty();
    if (outPose.hasPosition)
        outPose.position = clip.positionTrack.Sample(sampleTime);

    outPose.hasRotation = !clip.rotationTrack.keyframes.empty();
    if (outPose.hasRotation)
        outPose.rotation = clip.rotationTrack.Sample(sampleTime);

    outPose.hasScale = !clip.scaleTrack.keyframes.empty();
    if (outPose.hasScale)
        outPose.scale = clip.scaleTrack.Sample(sampleTime);

    if (!skel)
    {
        outPose.bonePositions.clear();
        outPose.boneRotations.clear();
        outPose.boneScales.clear();
        return;
    }

    if (const RetargetPlan* retargetPlan = GetOrBuildRetargetPlan(clip, *skel))
    {
        AnimationRetargeter::EvaluatePose(
            *retargetPlan,
            clip,
            sampleTime,
            m_RetargetScratch,
            outPose.bonePositions,
            outPose.boneRotations,
            outPose.boneScales);
        return;
    }

    outPose.bonePositions = skel->localPositions;
    outPose.boneRotations = skel->localRotations;
    outPose.boneScales = skel->localScales;

    const auto* boneIndices = GetOrBuildBoneCache(clip, *skel);
    if (!boneIndices)
        return;

    size_t boneCount = outPose.bonePositions.size();
    for (size_t i = 0; i < clip.propertyTracks.size(); ++i)
    {
        const auto& propTrack = clip.propertyTracks[i];
        if (!propTrack) continue;

        int32_t boneIdx = (*boneIndices)[i];
        if (boneIdx < 0 || static_cast<size_t>(boneIdx) >= boneCount)
            continue;

        auto type = propTrack->GetType();
        if (type == Animation::PropertyType::BoneVec3)
        {
            auto* boneTrack = static_cast<const Animation::BonePropertyTrack<glm::vec3>*>(propTrack.get());
            if (boneTrack->track.keyframes.empty()) continue;

            glm::vec3 val = boneTrack->Sample(sampleTime);
            if (boneTrack->transformType == Animation::BoneTransformType::Position)
                outPose.bonePositions[boneIdx] = val;
            else if (boneTrack->transformType == Animation::BoneTransformType::Scale)
                outPose.boneScales[boneIdx] = val;
        }
        else if (type == Animation::PropertyType::BoneQuat)
        {
            auto* boneTrack = static_cast<const Animation::BonePropertyTrack<glm::quat>*>(propTrack.get());
            if (boneTrack->track.keyframes.empty()) continue;

            if (boneTrack->transformType == Animation::BoneTransformType::Rotation)
                outPose.boneRotations[boneIdx] = boneTrack->Sample(sampleTime);
        }
    }
}

void AnimationSystem::UpdateSkeletonBones(SkeletonComponent& skel)
{
    if (!skel.isInitialized)
        skel.InitFromAsset();

    auto skeletonAsset = skel.GetSkeleton();
    if (!skeletonAsset || !skeletonAsset->IsValid())
        return;

    uint32_t boneCount = skeletonAsset->GetBoneCount();
    if (boneCount == 0)
        return;

    if (skel.localPositions.size() != boneCount ||
        skel.localRotations.size() != boneCount ||
        skel.localScales.size() != boneCount)
    {
        return;
    }

    if (skel.modelSpaceMatrices.size() != boneCount) skel.modelSpaceMatrices.resize(boneCount);
    if (skel.skinningPalette.size() != boneCount) skel.skinningPalette.resize(boneCount);

    for (uint32_t i = 0; i < boneCount; ++i)
    {
        glm::mat4 translation = glm::translate(glm::mat4(1.0f), skel.localPositions[i]);
        glm::mat4 rotation = glm::mat4_cast(skel.localRotations[i]);
        glm::mat4 scale = glm::scale(glm::mat4(1.0f), skel.localScales[i]);

        glm::mat4 localTransform = translation * rotation * scale;

        int32_t parentIndex = skeletonAsset->GetParentIndex(i);
        if (parentIndex >= 0 && parentIndex < static_cast<int32_t>(i))
        {
            skel.modelSpaceMatrices[i] = skel.modelSpaceMatrices[parentIndex] * localTransform;
        }
        else
        {
            skel.modelSpaceMatrices[i] = localTransform;
        }

        skel.skinningPalette[i] = skel.modelSpaceMatrices[i] * skeletonAsset->GetInverseBindMatrix(i);
    }
}

void AnimationSystem::ApplyBoneTrack(const Animation::IPropertyTrack& track, SkeletonComponent& skel, float time)
{
    if (!skel.isInitialized)
        skel.InitFromAsset();

    auto skeletonAsset = skel.GetSkeleton();
    if (!skeletonAsset || !skeletonAsset->IsValid())
        return;

    int32_t boneIdx = skeletonAsset->FindBoneIndex(track.targetPath);
    if (boneIdx < 0 || static_cast<size_t>(boneIdx) >= skel.localPositions.size())
        return;

    auto type = track.GetType();
    if (type == Animation::PropertyType::BoneVec3)
    {
        const auto& boneTrack = static_cast<const Animation::BonePropertyTrack<glm::vec3>&>(track);
        if (boneTrack.track.keyframes.empty()) return;

        glm::vec3 val = boneTrack.Sample(time);
        if (boneTrack.transformType == Animation::BoneTransformType::Position)
            skel.localPositions[boneIdx] = val;
        else if (boneTrack.transformType == Animation::BoneTransformType::Scale)
            skel.localScales[boneIdx] = val;
    }
    else if (type == Animation::PropertyType::BoneQuat)
    {
        const auto& boneTrack = static_cast<const Animation::BonePropertyTrack<glm::quat>&>(track);
        if (boneTrack.track.keyframes.empty()) return;

        if (boneTrack.transformType == Animation::BoneTransformType::Rotation)
            skel.localRotations[boneIdx] = boneTrack.Sample(time);
    }
}

void AnimationSystem::EvaluateClipAtTime(entt::entity entity, const Animation::AnimationClip& clip, float time)
{
    auto& reg = m_Scene.GetRegistry();
    if (entity == entt::null || !reg.valid(entity))
        return;

    SkeletonComponent* skel = reg.try_get<SkeletonComponent>(entity);
    if (skel && !skel->isInitialized)
        skel->InitFromAsset();

    SampleClipPose(clip, time, skel, m_CurrentPose);

    if (auto* transform = reg.try_get<TransformComponent>(entity))
    {
        if (m_CurrentPose.hasPosition)
        {
            transform->SetPosition(m_CurrentPose.position);
            transform->SetDirty();
        }

        if (m_CurrentPose.hasRotation)
        {
            transform->SetRotation(m_CurrentPose.rotation);
            transform->SetDirty();
        }

        if (m_CurrentPose.hasScale)
        {
            transform->SetScale(m_CurrentPose.scale);
            transform->SetDirty();
        }
    }

    if (skel && !m_CurrentPose.bonePositions.empty())
    {
        skel->localPositions = m_CurrentPose.bonePositions;
        skel->localRotations = m_CurrentPose.boneRotations;
        skel->localScales = m_CurrentPose.boneScales;
        UpdateSkeletonBones(*skel);
    }

    for (const auto& propTrack : clip.propertyTracks)
    {
        if (!propTrack) continue;
        auto type = propTrack->GetType();
        if (type == Animation::PropertyType::BoneVec3 || type == Animation::PropertyType::BoneQuat)
            continue;

        entt::entity targetEntity = ResolveAnimPath(entity, propTrack->targetPath);
        if (targetEntity != entt::null && reg.valid(targetEntity))
        {
            propTrack->Apply(reg, targetEntity, time);
        }
    }
}

void AnimationSystem::Update(float dt)
{
    auto& reg = m_Scene.GetRegistry();
    auto view = reg.view<AnimatorComponent, TransformComponent>();

    for (auto entity : view)
    {
        if (!reg.valid(entity) || !m_Scene.IsEntityActive(entity))
            continue;

        auto& animator = view.get<AnimatorComponent>(entity);
        auto& transform = view.get<TransformComponent>(entity);

        if (animator.treeAsset && animator.library)
        {
            if (!animator.treeRuntime.initialized)
                animator.treeRuntime.InitFromTree(animator.treeAsset->GetTree());

            SkeletonComponent* skel = reg.try_get<SkeletonComponent>(entity);
            if (skel && !skel->isInitialized)
                skel->InitFromAsset();

            if (animator.isPlaying)
                UpdateAnimationTree(entity, animator, transform, skel, dt);
            continue;
        }

        if (!animator.currentClip || animator.currentClip->duration <= 0.0f)
            continue;

        const auto& clip = animator.currentClip;
        float duration = clip->duration;

        if (animator.isPlaying)
        {
            if (!animator.isStarted)
            {
                animator.isStarted = true;
                m_EventQueue.push_back({ entity, Animation::EventType::Started, animator.currentClipName, "", "" });
            }

            float prevTime = animator.currentTime;
            float rawCurrTime = prevTime + dt * animator.playbackSpeed * animator.playbackDirection;

            PlaybackStepResult step = AdvanceClipTime(
                animator.currentTime,
                animator.playbackDirection,
                dt,
                animator.playbackSpeed,
                duration,
                clip->loopMode);

            if (step.finished)
                animator.isPlaying = false;

            DispatchClipEvents(
                entity,
                animator.currentClipName,
                *clip,
                prevTime,
                rawCurrTime,
                animator.currentTime,
                step,
                m_EventQueue);
        }

        bool crossFading = animator.isBlending && animator.previousClip && animator.previousClip->duration > 0.0f;
        float blendAlpha = 1.0f;
        if (crossFading)
        {
            animator.blendElapsed += dt;
            blendAlpha = animator.blendDuration > 0.0f
                ? std::clamp(animator.blendElapsed / animator.blendDuration, 0.0f, 1.0f)
                : 1.0f;

            if (animator.previousIsPlaying)
            {
                PlaybackStepResult prevStep = AdvanceClipTime(
                    animator.previousTime,
                    animator.previousPlaybackDirection,
                    dt,
                    animator.playbackSpeed,
                    animator.previousClip->duration,
                    animator.previousClip->loopMode);

                if (prevStep.finished)
                    animator.previousIsPlaying = false;
            }
        }

        if (animator.isPlaying || crossFading)
        {
            SkeletonComponent* skel = reg.any_of<SkeletonComponent>(entity)
                ? &reg.get<SkeletonComponent>(entity)
                : nullptr;

            if (skel && !skel->isInitialized)
                skel->InitFromAsset();

            SampleClipPose(*clip, animator.currentTime, skel, m_CurrentPose);

            if (crossFading)
            {
                SampleClipPose(*animator.previousClip, animator.previousTime, skel, m_PreviousPose);

                if (m_CurrentPose.hasPosition)
                {
                    glm::vec3 fromPos = m_PreviousPose.hasPosition ? m_PreviousPose.position : transform.GetPosition();
                    transform.SetPosition(glm::mix(fromPos, m_CurrentPose.position, blendAlpha));
                    transform.SetDirty();
                }

                if (m_CurrentPose.hasRotation)
                {
                    glm::quat fromRot = m_PreviousPose.hasRotation ? m_PreviousPose.rotation : transform.GetRotation();
                    transform.SetRotation(glm::slerp(fromRot, m_CurrentPose.rotation, blendAlpha));
                    transform.SetDirty();
                }

                if (m_CurrentPose.hasScale)
                {
                    glm::vec3 fromScale = m_PreviousPose.hasScale ? m_PreviousPose.scale : transform.GetScale();
                    transform.SetScale(glm::mix(fromScale, m_CurrentPose.scale, blendAlpha));
                    transform.SetDirty();
                }

                if (skel)
                {
                    BlendBonePoses(
                        m_PreviousPose.bonePositions,
                        m_PreviousPose.boneRotations,
                        m_PreviousPose.boneScales,
                        m_CurrentPose.bonePositions,
                        m_CurrentPose.boneRotations,
                        m_CurrentPose.boneScales,
                        blendAlpha,
                        *skel);
                }
            }
            else
            {
                if (m_CurrentPose.hasPosition)
                {
                    transform.SetPosition(m_CurrentPose.position);
                    transform.SetDirty();
                }

                if (m_CurrentPose.hasRotation)
                {
                    transform.SetRotation(m_CurrentPose.rotation);
                    transform.SetDirty();
                }

                if (m_CurrentPose.hasScale)
                {
                    transform.SetScale(m_CurrentPose.scale);
                    transform.SetDirty();
                }

                if (skel && !m_CurrentPose.bonePositions.empty())
                {
                    skel->localPositions = m_CurrentPose.bonePositions;
                    skel->localRotations = m_CurrentPose.boneRotations;
                    skel->localScales = m_CurrentPose.boneScales;
                }
            }

            if (animator.isPlaying)
            {
                for (const auto& propTrack : clip->propertyTracks)
                {
                    if (!propTrack) continue;
                    auto type = propTrack->GetType();
                    if (type == Animation::PropertyType::BoneVec3 || type == Animation::PropertyType::BoneQuat)
                        continue;

                    entt::entity targetEntity = ResolveAnimPathCached(entity, propTrack->targetPath);
                    if (targetEntity != entt::null && reg.valid(targetEntity))
                    {
                        propTrack->Apply(reg, targetEntity, animator.currentTime);
                    }
                }
            }
        }

        if (animator.isBlending && blendAlpha >= 1.0f)
        {
            animator.isBlending = false;
            animator.previousClip = nullptr;
            animator.previousIsPlaying = false;
        }
    }

    auto skeletonView = reg.view<SkeletonComponent>();
    for (auto entity : skeletonView)
    {
        if (!reg.valid(entity) || !m_Scene.IsEntityActive(entity))
            continue;

        auto& skel = skeletonView.get<SkeletonComponent>(entity);
        glm::mat4 worldMat(1.0f);
        if (auto* tc = reg.try_get<TransformComponent>(entity))
            worldMat = tc->GetWorldMatrix();

        if (auto* ikComp = reg.try_get<IKComponent>(entity))
        {
            Physics::PhysicsWorld* physWorld = &m_Scene.GetPhysicsSystem().GetPhysicsWorld();
            IKSolver::Update(skel, *ikComp, worldMat, entity, &m_Scene, physWorld, dt);
        }

        SpringBoneEvalSettings evalSettings;
        if (auto* sbComp = reg.try_get<SpringBoneComponent>(entity))
        {
            evalSettings.enabled = sbComp->enabled;
            evalSettings.weight = sbComp->weight;
            evalSettings.stiffnessScale = sbComp->stiffnessScale;
            evalSettings.gravityScale = sbComp->gravityScale;
            evalSettings.externalForce = sbComp->externalForce;
        }

        SpringBoneSolver::Update(skel, worldMat, dt, evalSettings);
        UpdateSkeletonBones(skel);
    }

    auto attachView = reg.view<BoneAttachmentComponent, TransformComponent>();
    for (auto entity : attachView)
    {
        if (!reg.valid(entity) || !m_Scene.IsEntityActive(entity))
            continue;

        auto& attach = attachView.get<BoneAttachmentComponent>(entity);
        if (!attach.enabled || attach.targetEntityUUID == 0 || attach.boneName.empty())
            continue;

        entt::entity targetEnt = m_Scene.GetEntityByUUID(EntityUUID(attach.targetEntityUUID));
        if (targetEnt == entt::null || !reg.valid(targetEnt))
            continue;

        auto* targetSkel = reg.try_get<SkeletonComponent>(targetEnt);
        auto* targetTc = reg.try_get<TransformComponent>(targetEnt);
        if (!targetSkel || !targetTc)
            continue;

        auto skelAsset = targetSkel->GetSkeleton();
        if (!skelAsset || !skelAsset->IsValid())
            continue;

        int32_t boneIdx = skelAsset->FindBoneIndex(attach.boneName);
        if (boneIdx < 0 || static_cast<size_t>(boneIdx) >= targetSkel->modelSpaceMatrices.size())
            continue;

        glm::mat4 boneWorld = targetTc->GetWorldMatrix() * targetSkel->modelSpaceMatrices[boneIdx];
        if (!attach.inheritScale)
        {
            float lx = glm::length(glm::vec3(boneWorld[0]));
            float ly = glm::length(glm::vec3(boneWorld[1]));
            float lz = glm::length(glm::vec3(boneWorld[2]));
            if (lx > 1e-6f) boneWorld[0] /= lx;
            if (ly > 1e-6f) boneWorld[1] /= ly;
            if (lz > 1e-6f) boneWorld[2] /= lz;
        }

        auto& tc = attachView.get<TransformComponent>(entity);
        glm::mat4 finalWorld = boneWorld * tc.GetLocalMatrix();
        tc.SetWorldMatrix(finalWorld);
        UpdateAttachedBounds(reg, entity, finalWorld);
        PropagateWorldMatrixToChildren(reg, entity, finalWorld);
    }
}

namespace {

bool EvaluateCondition(
    const Animation::AnimCondition& cond,
    const Animation::AnimationTree& tree,
    const Animation::AnimationTreeRuntime& rt)
{
    const auto* def = tree.FindParam(cond.paramName);
    if (!def)
        return false;

    if (def->type == Animation::AnimParamType::Trigger)
    {
        return rt.GetTrigger(cond.paramName);
    }
    if (def->type == Animation::AnimParamType::Bool)
    {
        bool val = rt.GetBool(cond.paramName);
        if (cond.op == Animation::AnimCompareOp::NotEqual)
            return val != cond.boolValue;
        return val == cond.boolValue;
    }

    float val = rt.GetFloat(cond.paramName);
    switch (cond.op)
    {
    case Animation::AnimCompareOp::Equal:        return std::fabs(val - cond.floatThreshold) < 1e-4f;
    case Animation::AnimCompareOp::NotEqual:     return std::fabs(val - cond.floatThreshold) >= 1e-4f;
    case Animation::AnimCompareOp::Greater:      return val > cond.floatThreshold;
    case Animation::AnimCompareOp::GreaterEqual: return val >= cond.floatThreshold;
    case Animation::AnimCompareOp::Less:         return val < cond.floatThreshold;
    case Animation::AnimCompareOp::LessEqual:    return val <= cond.floatThreshold;
    }
    return false;
}

void BuildBoneMask(
    const Animation::BoneMask& mask,
    const SkeletonAsset& skelAsset,
    std::vector<uint8_t>& outMask)
{
    uint32_t boneCount = skelAsset.GetBoneCount();
    outMask.assign(boneCount, 0);

    if (mask.IsEmpty())
    {
        std::fill(outMask.begin(), outMask.end(), 1);
        return;
    }

    if (!mask.rootBoneName.empty())
    {
        int32_t rootIdx = skelAsset.FindBoneIndex(mask.rootBoneName);
        if (rootIdx >= 0 && static_cast<uint32_t>(rootIdx) < boneCount)
        {
            outMask[rootIdx] = 1;
            for (uint32_t i = static_cast<uint32_t>(rootIdx) + 1; i < boneCount; ++i)
            {
                int32_t parentIdx = skelAsset.GetParentIndex(i);
                if (parentIdx >= 0 && outMask[parentIdx])
                    outMask[i] = 1;
            }
        }
    }

    for (const auto& boneName : mask.includeBones)
    {
        int32_t idx = skelAsset.FindBoneIndex(boneName);
        if (idx >= 0 && static_cast<uint32_t>(idx) < boneCount)
            outMask[idx] = 1;
    }
}

} // anonymous namespace

void AnimationSystem::UpdateAnimationTree(
    entt::entity entity,
    AnimatorComponent& animator,
    TransformComponent& transform,
    SkeletonComponent* skel,
    float dt)
{
    const auto& tree = animator.treeAsset->GetTree();
    auto& rt = animator.treeRuntime;
    const auto& lib = *animator.library;
    float globalSpeed = animator.playbackSpeed;

    auto blendPoseBuffers = [](const PoseBuffer& a, const PoseBuffer& b, float alpha, PoseBuffer& out)
    {
        out.hasPosition = a.hasPosition || b.hasPosition;
        if (a.hasPosition && b.hasPosition)
            out.position = glm::mix(a.position, b.position, alpha);
        else if (b.hasPosition)
            out.position = b.position;
        else if (a.hasPosition)
            out.position = a.position;

        out.hasRotation = a.hasRotation || b.hasRotation;
        if (a.hasRotation && b.hasRotation)
            out.rotation = glm::slerp(a.rotation, b.rotation, alpha);
        else if (b.hasRotation)
            out.rotation = b.rotation;
        else if (a.hasRotation)
            out.rotation = a.rotation;

        out.hasScale = a.hasScale || b.hasScale;
        if (a.hasScale && b.hasScale)
            out.scale = glm::mix(a.scale, b.scale, alpha);
        else if (b.hasScale)
            out.scale = b.scale;
        else if (a.hasScale)
            out.scale = a.scale;

        size_t boneCount = std::min(a.bonePositions.size(), b.bonePositions.size());
        out.bonePositions.resize(boneCount);
        out.boneRotations.resize(boneCount);
        out.boneScales.resize(boneCount);
        for (size_t i = 0; i < boneCount; ++i)
        {
            out.bonePositions[i] = glm::mix(a.bonePositions[i], b.bonePositions[i], alpha);
            out.boneRotations[i] = glm::slerp(a.boneRotations[i], b.boneRotations[i], alpha);
            out.boneScales[i] = glm::mix(a.boneScales[i], b.boneScales[i], alpha);
        }
    };

    auto evaluateState = [&](
        const Animation::AnimState& state,
        float& stateTime,
        float& stateNormTime,
        float& stateDir,
        bool dispatchEvents,
        PoseBuffer& outPose) -> bool
    {
        float effectiveSpeed = globalSpeed * state.speed;

        if (state.type == Animation::AnimStateType::Clip)
        {
            auto clip = lib.GetClip(state.clipName);
            if (!clip || clip->duration <= 0.0f)
                return false;

            float prevTime = stateTime;
            float rawCurrTime = prevTime + dt * effectiveSpeed * stateDir;
            PlaybackStepResult step = AdvanceClipTime(
                stateTime, stateDir, dt, effectiveSpeed, clip->duration, clip->loopMode);

            stateNormTime = std::clamp(stateTime / clip->duration, 0.0f, 1.0f);

            if (dispatchEvents)
            {
                DispatchClipEvents(entity, state.clipName, *clip, prevTime, rawCurrTime, stateTime, step, m_EventQueue);
            }

            SampleClipPose(*clip, stateTime, skel, outPose);
            return true;
        }

        if (state.type == Animation::AnimStateType::Blend1D)
        {
            if (state.blend1DPoints.empty())
                return false;

            // Gather sorted indices
            std::vector<size_t> order(state.blend1DPoints.size());
            for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                return state.blend1DPoints[a].threshold < state.blend1DPoints[b].threshold;
            });

            float paramVal = rt.GetFloat(state.blendParamX);
            size_t idxA = order.front();
            size_t idxB = order.back();
            float alpha = 0.0f;

            if (paramVal <= state.blend1DPoints[order.front()].threshold)
            {
                idxA = idxB = order.front();
                alpha = 0.0f;
            }
            else if (paramVal >= state.blend1DPoints[order.back()].threshold)
            {
                idxA = idxB = order.back();
                alpha = 0.0f;
            }
            else
            {
                for (size_t i = 0; i + 1 < order.size(); ++i)
                {
                    float t0 = state.blend1DPoints[order[i]].threshold;
                    float t1 = state.blend1DPoints[order[i + 1]].threshold;
                    if (paramVal >= t0 && paramVal <= t1)
                    {
                        idxA = order[i];
                        idxB = order[i + 1];
                        alpha = (t1 > t0) ? (paramVal - t0) / (t1 - t0) : 0.0f;
                        break;
                    }
                }
            }

            const auto& ptA = state.blend1DPoints[idxA];
            const auto& ptB = state.blend1DPoints[idxB];
            auto clipA = lib.GetClip(ptA.clipName);
            auto clipB = lib.GetClip(ptB.clipName);
            if (!clipA || clipA->duration <= 0.0f) return false;
            if (!clipB || clipB->duration <= 0.0f) { clipB = clipA; alpha = 0.0f; }

            float effDur = state.syncNormalizedTime
                ? glm::mix(clipA->duration, clipB->duration, alpha)
                : clipA->duration;
            if (effDur <= 1e-5f) effDur = 1.0f;

            float prevNorm = stateNormTime;
            float deltaNorm = (dt * effectiveSpeed) / effDur;
            float rawNorm = prevNorm + deltaNorm;
            bool looped = false;
            if (rawNorm >= 1.0f)
            {
                looped = true;
                stateNormTime = std::fmod(rawNorm, 1.0f);
            }
            else if (rawNorm < 0.0f)
            {
                looped = true;
                stateNormTime = 1.0f + std::fmod(rawNorm, 1.0f);
            }
            else
            {
                stateNormTime = rawNorm;
            }
            stateTime = stateNormTime * effDur;

            float timeA = state.syncNormalizedTime ? (stateNormTime * clipA->duration) : std::fmod(stateTime, clipA->duration);
            float timeB = state.syncNormalizedTime ? (stateNormTime * clipB->duration) : std::fmod(stateTime, clipB->duration);

            if (dispatchEvents)
            {
                const auto& domClip = (alpha >= 0.5f) ? *clipB : *clipA;
                const auto& domName = (alpha >= 0.5f) ? ptB.clipName : ptA.clipName;
                PlaybackStepResult step;
                step.looped = looped;
                step.effectiveDt = dt * effectiveSpeed;
                DispatchClipEvents(entity, domName, domClip, prevNorm * domClip.duration, rawNorm * domClip.duration, stateNormTime * domClip.duration, step, m_EventQueue);
            }

            if (idxA == idxB || alpha <= 1e-4f)
            {
                SampleClipPose(*clipA, timeA, skel, outPose);
            }
            else if (alpha >= 1.0f - 1e-4f)
            {
                SampleClipPose(*clipB, timeB, skel, outPose);
            }
            else
            {
                SampleClipPose(*clipA, timeA, skel, m_TreeTempPoseA);
                SampleClipPose(*clipB, timeB, skel, m_TreeTempPoseB);
                blendPoseBuffers(m_TreeTempPoseA, m_TreeTempPoseB, alpha, outPose);
            }
            return true;
        }

        if (state.type == Animation::AnimStateType::Blend2D)
        {
            if (state.blend2DPoints.empty())
                return false;

            glm::vec2 target(rt.GetFloat(state.blendParamX), rt.GetFloat(state.blendParamY));
            std::vector<float> weights(state.blend2DPoints.size(), 0.0f);
            float weightSum = 0.0f;
            int exactIdx = -1;

            for (size_t i = 0; i < state.blend2DPoints.size(); ++i)
            {
                glm::vec2 d = target - state.blend2DPoints[i].position;
                float dist2 = glm::dot(d, d);
                if (dist2 < 1e-6f)
                {
                    exactIdx = static_cast<int>(i);
                    break;
                }
                weights[i] = 1.0f / (dist2 + 1e-4f);
                weightSum += weights[i];
            }

            if (exactIdx >= 0)
            {
                std::fill(weights.begin(), weights.end(), 0.0f);
                weights[exactIdx] = 1.0f;
                weightSum = 1.0f;
            }
            else if (weightSum > 0.0f)
            {
                for (float& w : weights) w /= weightSum;
            }

            float effDur = 0.0f;
            float validWeightSum = 0.0f;
            size_t dominantIdx = 0;
            float dominantWeight = -1.0f;

            for (size_t i = 0; i < state.blend2DPoints.size(); ++i)
            {
                auto clip = lib.GetClip(state.blend2DPoints[i].clipName);
                if (!clip || clip->duration <= 0.0f)
                {
                    weights[i] = 0.0f;
                    continue;
                }
                effDur += weights[i] * clip->duration;
                validWeightSum += weights[i];
                if (weights[i] > dominantWeight)
                {
                    dominantWeight = weights[i];
                    dominantIdx = i;
                }
            }

            if (validWeightSum <= 1e-5f)
                return false;

            for (float& w : weights) w /= validWeightSum;
            effDur /= validWeightSum;
            if (effDur <= 1e-5f) effDur = 1.0f;

            float prevNorm = stateNormTime;
            float rawNorm = prevNorm + (dt * effectiveSpeed) / effDur;
            bool looped = false;
            if (rawNorm >= 1.0f)
            {
                looped = true;
                stateNormTime = std::fmod(rawNorm, 1.0f);
            }
            else if (rawNorm < 0.0f)
            {
                looped = true;
                stateNormTime = 1.0f + std::fmod(rawNorm, 1.0f);
            }
            else
            {
                stateNormTime = rawNorm;
            }
            stateTime = stateNormTime * effDur;

            if (dispatchEvents)
            {
                const auto& domPt = state.blend2DPoints[dominantIdx];
                if (auto domClip = lib.GetClip(domPt.clipName))
                {
                    PlaybackStepResult step;
                    step.looped = looped;
                    step.effectiveDt = dt * effectiveSpeed;
                    DispatchClipEvents(entity, domPt.clipName, *domClip, prevNorm * domClip->duration, rawNorm * domClip->duration, stateNormTime * domClip->duration, step, m_EventQueue);
                }
            }

            bool firstSample = true;
            for (size_t i = 0; i < state.blend2DPoints.size(); ++i)
            {
                float w = weights[i];
                if (w < 0.001f) continue;
                auto clip = lib.GetClip(state.blend2DPoints[i].clipName);
                if (!clip || clip->duration <= 0.0f) continue;

                float sampleT = state.syncNormalizedTime ? (stateNormTime * clip->duration) : std::fmod(stateTime, clip->duration);
                SampleClipPose(*clip, sampleT, skel, m_TreeTempPoseA);

                if (firstSample)
                {
                    outPose = m_TreeTempPoseA;
                    if (outPose.hasPosition) outPose.position *= w;
                    if (outPose.hasRotation) outPose.rotation = glm::quat(outPose.rotation.w * w, outPose.rotation.x * w, outPose.rotation.y * w, outPose.rotation.z * w);
                    if (outPose.hasScale) outPose.scale *= w;
                    for (size_t b = 0; b < outPose.bonePositions.size(); ++b)
                    {
                        outPose.bonePositions[b] *= w;
                        outPose.boneRotations[b] = glm::quat(outPose.boneRotations[b].w * w, outPose.boneRotations[b].x * w, outPose.boneRotations[b].y * w, outPose.boneRotations[b].z * w);
                        outPose.boneScales[b] *= w;
                    }
                    firstSample = false;
                }
                else
                {
                    if (m_TreeTempPoseA.hasPosition) outPose.position += m_TreeTempPoseA.position * w;
                    if (m_TreeTempPoseA.hasRotation)
                    {
                        glm::quat q = m_TreeTempPoseA.rotation;
                        if (glm::dot(outPose.rotation, q) < 0.0f) q = -q;
                        outPose.rotation = glm::quat(outPose.rotation.w + q.w * w, outPose.rotation.x + q.x * w, outPose.rotation.y + q.y * w, outPose.rotation.z + q.z * w);
                    }
                    if (m_TreeTempPoseA.hasScale) outPose.scale += m_TreeTempPoseA.scale * w;

                    size_t boneCount = std::min(outPose.bonePositions.size(), m_TreeTempPoseA.bonePositions.size());
                    for (size_t b = 0; b < boneCount; ++b)
                    {
                        outPose.bonePositions[b] += m_TreeTempPoseA.bonePositions[b] * w;
                        glm::quat q = m_TreeTempPoseA.boneRotations[b];
                        if (glm::dot(outPose.boneRotations[b], q) < 0.0f) q = -q;
                        outPose.boneRotations[b] = glm::quat(
                            outPose.boneRotations[b].w + q.w * w,
                            outPose.boneRotations[b].x + q.x * w,
                            outPose.boneRotations[b].y + q.y * w,
                            outPose.boneRotations[b].z + q.z * w);
                        outPose.boneScales[b] += m_TreeTempPoseA.boneScales[b] * w;
                    }
                }
            }

            if (!firstSample)
            {
                if (outPose.hasRotation) outPose.rotation = glm::normalize(outPose.rotation);
                for (auto& q : outPose.boneRotations)
                    q = glm::normalize(q);
            }
            return !firstSample;
        }

        return false;
    };

    auto evaluateLayer = [&](const Animation::AnimLayer& layer, Animation::AnimLayerRuntime& lr, PoseBuffer& outPose) -> bool
    {
        if (!layer.enabled || layer.states.empty())
            return false;

        if (lr.currentStateName.empty() || !layer.FindState(lr.currentStateName))
        {
            lr.currentStateName = !layer.entryState.empty() ? layer.entryState : layer.states.front().name;
            lr.stateTime = 0.0f;
            lr.stateNormalizedTime = 0.0f;
            lr.stateDirection = 1.0f;
            lr.isTransitioning = false;
        }

        // Check outgoing transitions when not currently transitioning
        if (!lr.isTransitioning)
        {
            for (const auto& tr : layer.transitions)
            {
                if (tr.fromState != lr.currentStateName)
                    continue;
                if (!layer.FindState(tr.toState))
                    continue;
                if (tr.conditions.empty() && !tr.hasExitTime)
                    continue;
                if (tr.hasExitTime && lr.stateNormalizedTime < tr.exitTime)
                    continue;

                bool allMet = true;
                for (const auto& cond : tr.conditions)
                {
                    if (!EvaluateCondition(cond, tree, rt))
                    {
                        allMet = false;
                        break;
                    }
                }

                if (allMet)
                {
                    // Consume any triggers used by this transition
                    for (const auto& cond : tr.conditions)
                    {
                        if (const auto* def = tree.FindParam(cond.paramName); def && def->type == Animation::AnimParamType::Trigger)
                            rt.ResetTrigger(cond.paramName);
                    }

                    if (tr.blendDuration > 0.0f)
                    {
                        lr.previousStateName = lr.currentStateName;
                        lr.previousStateTime = lr.stateTime;
                        lr.previousStateNormalizedTime = lr.stateNormalizedTime;
                        lr.previousStateDirection = lr.stateDirection;
                        lr.isTransitioning = true;
                        lr.transitionDuration = tr.blendDuration;
                        lr.transitionElapsed = 0.0f;
                    }
                    else
                    {
                        lr.previousStateName.clear();
                        lr.isTransitioning = false;
                        lr.transitionDuration = 0.0f;
                        lr.transitionElapsed = 0.0f;
                    }
                    lr.currentStateName = tr.toState;
                    lr.stateTime = 0.0f;
                    lr.stateNormalizedTime = 0.0f;
                    lr.stateDirection = 1.0f;
                    break;
                }
            }
        }

        const auto* currState = layer.FindState(lr.currentStateName);
        if (!currState)
            return false;

        if (!lr.isTransitioning)
        {
            return evaluateState(*currState, lr.stateTime, lr.stateNormalizedTime, lr.stateDirection, true, outPose);
        }

        lr.transitionElapsed += dt;
        float alpha = lr.transitionDuration > 0.0f
            ? std::clamp(lr.transitionElapsed / lr.transitionDuration, 0.0f, 1.0f)
            : 1.0f;

        const auto* prevState = layer.FindState(lr.previousStateName);
        bool hasCurr = evaluateState(*currState, lr.stateTime, lr.stateNormalizedTime, lr.stateDirection, alpha >= 0.5f, m_CurrentPose);
        bool hasPrev = prevState
            ? evaluateState(*prevState, lr.previousStateTime, lr.previousStateNormalizedTime, lr.previousStateDirection, alpha < 0.5f, m_PreviousPose)
            : false;

        if (alpha >= 1.0f)
        {
            lr.isTransitioning = false;
            lr.previousStateName.clear();
        }

        if (hasCurr && hasPrev)
        {
            blendPoseBuffers(m_PreviousPose, m_CurrentPose, alpha, outPose);
            return true;
        }
        if (hasCurr)
        {
            outPose = m_CurrentPose;
            return true;
        }
        if (hasPrev)
        {
            outPose = m_PreviousPose;
            return true;
        }
        return false;
    };

    // 1. Evaluate Base Layer
    bool hasBase = evaluateLayer(tree.baseLayer, rt.baseLayer, m_TreeBasePose);
    if (!hasBase)
        return;

    // 2. Evaluate Overlay Layer (Upper Body / BoneMask)
    if (tree.overlayLayer.enabled && !tree.overlayLayer.states.empty())
    {
        float weight = rt.overlayLayer.layerWeightOverride >= 0.0f
            ? rt.overlayLayer.layerWeightOverride
            : (!tree.overlayLayer.weightParamName.empty()
                ? rt.GetFloat(tree.overlayLayer.weightParamName)
                : tree.overlayLayer.defaultWeight);
        weight = std::clamp(weight, 0.0f, 1.0f);

        if (evaluateLayer(tree.overlayLayer, rt.overlayLayer, m_TreeOverlayPose) && weight > 0.0001f && skel)
        {
            auto skelAsset = skel->GetSkeleton();
            if (skelAsset && skelAsset->IsValid())
            {
                std::vector<uint8_t> mask;
                BuildBoneMask(tree.overlayLayer.boneMask, *skelAsset, mask);

                size_t boneCount = std::min({ m_TreeBasePose.bonePositions.size(), m_TreeOverlayPose.bonePositions.size(), mask.size() });
                for (size_t i = 0; i < boneCount; ++i)
                {
                    if (!mask[i])
                        continue;

                    if (tree.overlayLayer.blendMode == Animation::AnimLayerBlendMode::Override)
                    {
                        m_TreeBasePose.bonePositions[i] = glm::mix(m_TreeBasePose.bonePositions[i], m_TreeOverlayPose.bonePositions[i], weight);
                        m_TreeBasePose.boneRotations[i] = glm::slerp(m_TreeBasePose.boneRotations[i], m_TreeOverlayPose.boneRotations[i], weight);
                        m_TreeBasePose.boneScales[i] = glm::mix(m_TreeBasePose.boneScales[i], m_TreeOverlayPose.boneScales[i], weight);
                    }
                    else // Additive relative to bind pose
                    {
                        uint32_t bi = static_cast<uint32_t>(i);
                        glm::vec3 bindPos = skelAsset->GetBindPosition(bi);
                        glm::quat bindRot = skelAsset->GetBindRotation(bi);
                        glm::vec3 bindScale = skelAsset->GetBindScale(bi);

                        m_TreeBasePose.bonePositions[i] += (m_TreeOverlayPose.bonePositions[i] - bindPos) * weight;

                        glm::quat deltaRot = m_TreeOverlayPose.boneRotations[i] * glm::inverse(bindRot);
                        glm::quat weightedDelta = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), deltaRot, weight);
                        m_TreeBasePose.boneRotations[i] = glm::normalize(weightedDelta * m_TreeBasePose.boneRotations[i]);

                        glm::vec3 safeBindScale = glm::max(bindScale, glm::vec3(1e-4f));
                        glm::vec3 scaleRatio = m_TreeOverlayPose.boneScales[i] / safeBindScale;
                        m_TreeBasePose.boneScales[i] *= glm::mix(glm::vec3(1.0f), scaleRatio, weight);
                    }
                }
            }
        }
    }

    // 3. Apply final pose to TransformComponent & SkeletonComponent
    if (m_TreeBasePose.hasPosition)
        transform.SetPosition(m_TreeBasePose.position);
    if (m_TreeBasePose.hasRotation)
        transform.SetRotation(m_TreeBasePose.rotation);
    if (m_TreeBasePose.hasScale)
        transform.SetScale(m_TreeBasePose.scale);

    if (skel && !m_TreeBasePose.bonePositions.empty())
    {
        skel->localPositions = m_TreeBasePose.bonePositions;
        skel->localRotations = m_TreeBasePose.boneRotations;
        skel->localScales = m_TreeBasePose.boneScales;
    }
}

}
