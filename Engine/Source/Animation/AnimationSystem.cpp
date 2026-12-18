#include "rvelapch.h"
#include "Animation/AnimationSystem.h"
#include "Animation/BonePropertyTrack.h"
#include "Asset/AssetManager.h"
#include "Scene/Components/AnimatorComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/TagComponent.h"
#include "Scene/Scene.h"
#include <glm/gtx/transform.hpp>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace rv {

namespace {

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
        UpdateSkeletonBones(skel);
    }
}

}
