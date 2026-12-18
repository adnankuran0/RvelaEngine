#include "rvelapch.h"
#include "Animation/IKSolver.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Scene/Components/IKComponent.h"
#include "Scene/Scene.h"
#include "Scene/Components/TransformComponent.h"
#include "Asset/Types/SkeletonAsset.h"
#include "Physics/PhysicsWorld.h"

#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace rv {

namespace {

glm::quat ExtractWorldRotation(const glm::mat4& m)
{
    glm::vec3 x = glm::vec3(m[0]);
    glm::vec3 y = glm::vec3(m[1]);
    glm::vec3 z = glm::vec3(m[2]);
    float lx = glm::length(x);
    float ly = glm::length(y);
    float lz = glm::length(z);
    if (lx < 1e-6f || ly < 1e-6f || lz < 1e-6f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    glm::mat3 rotMat(x / lx, y / ly, z / lz);
    return glm::normalize(glm::quat_cast(rotMat));
}

glm::quat SafeFromToRotation(const glm::vec3& fromDir, const glm::vec3& toDir)
{
    float cosTheta = glm::clamp(glm::dot(fromDir, toDir), -1.0f, 1.0f);
    if (cosTheta > 0.99999f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (cosTheta < -0.99999f)
    {
        glm::vec3 ortho = glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), fromDir);
        if (glm::length2(ortho) < 1e-5f)
            ortho = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), fromDir);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(ortho));
    }
    return glm::normalize(glm::rotation(fromDir, toDir));
}

void ComputeModelMatrices(SkeletonComponent& skel, const SkeletonAsset& skelAsset)
{
    uint32_t boneCount = skelAsset.GetBoneCount();
    if (skel.modelSpaceMatrices.size() != boneCount)
        skel.modelSpaceMatrices.resize(boneCount, glm::mat4(1.0f));

    for (uint32_t i = 0; i < boneCount; ++i)
    {
        glm::mat4 t = glm::translate(glm::mat4(1.0f), skel.localPositions[i]);
        glm::mat4 r = glm::mat4_cast(skel.localRotations[i]);
        glm::mat4 s = glm::scale(glm::mat4(1.0f), skel.localScales[i]);
        glm::mat4 localMat = t * r * s;

        int32_t parentIdx = skelAsset.GetParentIndex(i);
        if (parentIdx >= 0 && parentIdx < static_cast<int32_t>(i))
            skel.modelSpaceMatrices[i] = skel.modelSpaceMatrices[parentIdx] * localMat;
        else
            skel.modelSpaceMatrices[i] = localMat;
    }
}

void ApplyWorldRotationDelta(
    SkeletonComponent& skel,
    const SkeletonAsset& skelAsset,
    const glm::mat4& entityWorldMatrix,
    int32_t boneIdx,
    const glm::quat& worldDelta,
    float weight)
{
    uint32_t boneCount = skelAsset.GetBoneCount();
    if (boneIdx < 0 || static_cast<uint32_t>(boneIdx) >= boneCount)
        return;

    int32_t parentIdx = skelAsset.GetParentIndex(static_cast<uint32_t>(boneIdx));
    glm::mat4 parentWorldMat = (parentIdx >= 0 && static_cast<uint32_t>(parentIdx) < boneCount)
        ? (entityWorldMatrix * skel.modelSpaceMatrices[parentIdx])
        : entityWorldMatrix;

    glm::quat parentWorldRot = ExtractWorldRotation(parentWorldMat);
    glm::quat localDelta = glm::normalize(glm::inverse(parentWorldRot) * worldDelta * parentWorldRot);
    glm::quat targetLocalRot = glm::normalize(localDelta * skel.localRotations[boneIdx]);

    if (weight < 0.9999f)
        skel.localRotations[boneIdx] = glm::normalize(glm::slerp(skel.localRotations[boneIdx], targetLocalRot, weight));
    else
        skel.localRotations[boneIdx] = targetLocalRot;
}

float SmoothAlpha(float speed, float dt)
{
    if (speed <= 0.0f || dt <= 0.0f)
        return 1.0f;
    return 1.0f - std::exp(-speed * dt);
}

bool Vec3NearlyEqual(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f)
{
    return glm::length2(a - b) <= eps * eps;
}

bool QuatNearlyEqual(const glm::quat& a, const glm::quat& b, float eps = 1e-4f)
{
    return std::abs(glm::dot(a, b)) >= (1.0f - eps);
}

void RestoreBackedUpPoses(SkeletonComponent& skel, IKRuntimeState& rt)
{
    size_t count = std::min(rt.hasBackup.size(), skel.localPositions.size());
    for (size_t i = 0; i < count; ++i)
    {
        if (!rt.hasBackup[i])
            continue;
        if (Vec3NearlyEqual(skel.localPositions[i], rt.lastOutputPositions[i]))
            skel.localPositions[i] = rt.baseLocalPositions[i];
        if (QuatNearlyEqual(skel.localRotations[i], rt.lastOutputRotations[i]))
            skel.localRotations[i] = rt.baseLocalRotations[i];
    }
}

void PrepareBoneBackups(SkeletonComponent& skel, IKRuntimeState& rt, uint32_t boneCount)
{
    if (rt.hasBackup.size() != boneCount)
    {
        rt.baseLocalPositions.assign(boneCount, glm::vec3(0.0f));
        rt.baseLocalRotations.assign(boneCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        rt.lastOutputPositions.assign(boneCount, glm::vec3(0.0f));
        rt.lastOutputRotations.assign(boneCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        rt.hasBackup.assign(boneCount, 0);
        return;
    }

    for (uint32_t i = 0; i < boneCount; ++i)
    {
        if (!rt.hasBackup[i])
            continue;

        if (Vec3NearlyEqual(skel.localPositions[i], rt.lastOutputPositions[i]))
            skel.localPositions[i] = rt.baseLocalPositions[i];
        else
            rt.baseLocalPositions[i] = skel.localPositions[i];

        if (QuatNearlyEqual(skel.localRotations[i], rt.lastOutputRotations[i]))
            skel.localRotations[i] = rt.baseLocalRotations[i];
        else
            rt.baseLocalRotations[i] = skel.localRotations[i];
    }
}

void RecordBoneBackup(const SkeletonComponent& skel, IKRuntimeState& rt, int32_t idx)
{
    if (idx < 0 || static_cast<size_t>(idx) >= rt.hasBackup.size())
        return;
    if (rt.hasBackup[idx])
        return;
    rt.baseLocalPositions[idx] = skel.localPositions[idx];
    rt.baseLocalRotations[idx] = skel.localRotations[idx];
    rt.hasBackup[idx] = 1;
}

void CommitModifiedBones(const SkeletonComponent& skel, IKRuntimeState& rt)
{
    size_t count = std::min(rt.hasBackup.size(), skel.localPositions.size());
    for (size_t i = 0; i < count; ++i)
    {
        if (!rt.hasBackup[i])
            continue;
        rt.lastOutputPositions[i] = skel.localPositions[i];
        rt.lastOutputRotations[i] = skel.localRotations[i];
    }
}

}

void IKSolver::SolveTwoBone(
    SkeletonComponent& skel,
    const SkeletonAsset& skelAsset,
    const glm::mat4& entityWorldMatrix,
    int32_t rootIdx,
    int32_t midIdx,
    int32_t tipIdx,
    const glm::vec3& targetWorldPos,
    bool usePole,
    const glm::vec3& poleWorldPos,
    float weight)
{
    weight = glm::clamp(weight, 0.0f, 1.0f);
    if (weight <= 0.0001f)
        return;

    uint32_t boneCount = skelAsset.GetBoneCount();
    if (rootIdx < 0 || midIdx < 0 || tipIdx < 0 ||
        static_cast<uint32_t>(rootIdx) >= boneCount ||
        static_cast<uint32_t>(midIdx) >= boneCount ||
        static_cast<uint32_t>(tipIdx) >= boneCount)
        return;

    glm::vec3 pRoot = glm::vec3((entityWorldMatrix * skel.modelSpaceMatrices[rootIdx])[3]);
    glm::vec3 pMid = glm::vec3((entityWorldMatrix * skel.modelSpaceMatrices[midIdx])[3]);
    glm::vec3 pTip = glm::vec3((entityWorldMatrix * skel.modelSpaceMatrices[tipIdx])[3]);

    float lenA = glm::length(pMid - pRoot);
    float lenB = glm::length(pTip - pMid);
    if (lenA < 1e-5f || lenB < 1e-5f)
        return;

    glm::vec3 toTarget = targetWorldPos - pRoot;
    float rawDist = glm::length(toTarget);
    if (rawDist < 1e-5f)
        return;

    float minDist = std::abs(lenA - lenB) + 1e-4f;
    float maxDist = (lenA + lenB) - 1e-4f;
    float dist = glm::clamp(rawDist, minDist, maxDist);
    glm::vec3 dirTarget = toTarget / rawDist;

    float cosAngleA = glm::clamp((lenA * lenA + dist * dist - lenB * lenB) / (2.0f * lenA * dist), -1.0f, 1.0f);
    float angleA = std::acos(cosAngleA);

    glm::vec3 bendDir;
    if (usePole)
    {
        glm::vec3 toPole = poleWorldPos - pRoot;
        bendDir = toPole - dirTarget * glm::dot(toPole, dirTarget);
    }
    else
    {
        glm::vec3 toMid = pMid - pRoot;
        bendDir = toMid - dirTarget * glm::dot(toMid, dirTarget);
    }

    if (glm::length2(bendDir) < 1e-8f)
    {
        glm::vec3 refAxis = (std::abs(dirTarget.y) < 0.9f) ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
        bendDir = glm::cross(dirTarget, refAxis);
    }
    bendDir = glm::normalize(bendDir);

    glm::vec3 desiredMid = pRoot + (dirTarget * std::cos(angleA) + bendDir * std::sin(angleA)) * lenA;
    glm::vec3 desiredTip = pRoot + dirTarget * dist;

    glm::vec3 curUpperDir = glm::normalize(pMid - pRoot);
    glm::vec3 newUpperDir = glm::normalize(desiredMid - pRoot);
    glm::quat worldDeltaRoot = SafeFromToRotation(curUpperDir, newUpperDir);

    ApplyWorldRotationDelta(skel, skelAsset, entityWorldMatrix, rootIdx, worldDeltaRoot, weight);
    ComputeModelMatrices(skel, skelAsset);

    pMid = glm::vec3((entityWorldMatrix * skel.modelSpaceMatrices[midIdx])[3]);
    pTip = glm::vec3((entityWorldMatrix * skel.modelSpaceMatrices[tipIdx])[3]);

    glm::vec3 curLowerDir = pTip - pMid;
    glm::vec3 newLowerDir = desiredTip - pMid;
    if (glm::length2(curLowerDir) > 1e-10f && glm::length2(newLowerDir) > 1e-10f)
    {
        glm::quat worldDeltaMid = SafeFromToRotation(glm::normalize(curLowerDir), glm::normalize(newLowerDir));
        ApplyWorldRotationDelta(skel, skelAsset, entityWorldMatrix, midIdx, worldDeltaMid, weight);
        ComputeModelMatrices(skel, skelAsset);
    }
}

void IKSolver::SolveLookAt(
    SkeletonComponent& skel,
    const SkeletonAsset& skelAsset,
    const glm::mat4& entityWorldMatrix,
    int32_t boneIdx,
    const glm::vec3& targetWorldPos,
    const glm::vec3& localForwardAxis,
    float maxAngleDeg,
    float weight)
{
    weight = glm::clamp(weight, 0.0f, 1.0f);
    if (weight <= 0.0001f)
        return;

    uint32_t boneCount = skelAsset.GetBoneCount();
    if (boneIdx < 0 || static_cast<uint32_t>(boneIdx) >= boneCount)
        return;

    glm::vec3 fwdAxis = (glm::length2(localForwardAxis) > 1e-6f)
        ? glm::normalize(localForwardAxis)
        : glm::vec3(0.0f, 0.0f, 1.0f);

    glm::mat4 boneWorldMat = entityWorldMatrix * skel.modelSpaceMatrices[boneIdx];
    glm::vec3 bonePos = glm::vec3(boneWorldMat[3]);
    glm::vec3 toTarget = targetWorldPos - bonePos;
    if (glm::length2(toTarget) < 1e-8f)
        return;

    glm::quat boneWorldRot = ExtractWorldRotation(boneWorldMat);
    glm::vec3 currentFwd = glm::normalize(boneWorldRot * fwdAxis);
    glm::vec3 desiredFwd = glm::normalize(toTarget);

    float maxRad = glm::radians(glm::clamp(maxAngleDeg, 0.0f, 179.0f));
    float cosAngle = glm::clamp(glm::dot(currentFwd, desiredFwd), -1.0f, 1.0f);
    float angle = std::acos(cosAngle);
    if (angle > maxRad && angle > 1e-5f)
    {
        glm::vec3 axis = glm::cross(currentFwd, desiredFwd);
        if (glm::length2(axis) > 1e-8f)
            desiredFwd = glm::normalize(glm::angleAxis(maxRad, glm::normalize(axis)) * currentFwd);
    }

    glm::quat worldDelta = SafeFromToRotation(currentFwd, desiredFwd);
    ApplyWorldRotationDelta(skel, skelAsset, entityWorldMatrix, boneIdx, worldDelta, weight);
    ComputeModelMatrices(skel, skelAsset);
}

void IKSolver::Update(
    SkeletonComponent& skel,
    IKComponent& ik,
    const glm::mat4& entityWorldMatrix,
    entt::entity selfEntity,
    const Scene* scene,
    Physics::PhysicsWorld* physicsWorld,
    float dt)
{
    if (!skel.isInitialized)
        return;

    if (!ik.enabled || ik.weight <= 0.0001f)
    {
        RestoreBackedUpPoses(skel, ik.runtime);
        ik.runtime.Reset();
        return;
    }

    auto skelAsset = skel.GetSkeleton();
    if (!skelAsset || !skelAsset->IsValid())
        return;

    uint32_t boneCount = skelAsset->GetBoneCount();
    if (skel.localPositions.size() != boneCount ||
        skel.localRotations.size() != boneCount ||
        skel.localScales.size() != boneCount)
        return;

    const float globalWeight = glm::clamp(ik.weight, 0.0f, 1.0f);
    PrepareBoneBackups(skel, ik.runtime, boneCount);
    ComputeModelMatrices(skel, *skelAsset);

    if (ik.footIK.enabled && ik.footIK.weight > 0.0001f)
    {
        const auto& f = ik.footIK;
        const float footEffWeight = globalWeight * glm::clamp(f.weight, 0.0f, 1.0f);
        const glm::quat entityWorldRot = ExtractWorldRotation(entityWorldMatrix);
        const glm::vec3 worldPoleOffset = entityWorldRot * f.poleOffset;

        int32_t pelvisIdx = f.pelvisBone.empty() ? -1 : skelAsset->FindBoneIndex(f.pelvisBone);
        int32_t lThigh = f.leftThighBone.empty() ? -1 : skelAsset->FindBoneIndex(f.leftThighBone);
        int32_t lCalf = f.leftCalfBone.empty() ? -1 : skelAsset->FindBoneIndex(f.leftCalfBone);
        int32_t lFoot = f.leftFootBone.empty() ? -1 : skelAsset->FindBoneIndex(f.leftFootBone);

        int32_t rThigh = f.rightThighBone.empty() ? -1 : skelAsset->FindBoneIndex(f.rightThighBone);
        int32_t rCalf = f.rightCalfBone.empty() ? -1 : skelAsset->FindBoneIndex(f.rightCalfBone);
        int32_t rFoot = f.rightFootBone.empty() ? -1 : skelAsset->FindBoneIndex(f.rightFootBone);

        RecordBoneBackup(skel, ik.runtime, pelvisIdx);
        RecordBoneBackup(skel, ik.runtime, lThigh);
        RecordBoneBackup(skel, ik.runtime, lCalf);
        RecordBoneBackup(skel, ik.runtime, lFoot);
        RecordBoneBackup(skel, ik.runtime, rThigh);
        RecordBoneBackup(skel, ik.runtime, rCalf);
        RecordBoneBackup(skel, ik.runtime, rFoot);

        const float footAlpha = SmoothAlpha(f.footSmoothSpeed, dt);
        const float pelvisAlpha = SmoothAlpha(f.pelvisSmoothSpeed, dt);
        const float entityRootY = entityWorldMatrix[3].y;

        auto probeFoot = [&](int32_t footIdx, float& smoothedOffsetY, float& smoothedHitWeight, glm::quat& smoothedGroundRot, IKFootDebugInfo& dbg, glm::vec3& outAnimFootPos, glm::quat& outAnimFootRot, float& outRawOffsetY, bool& outRawHit) -> bool
        {
            dbg = {};
            outRawOffsetY = 0.0f;
            outRawHit = false;
            if (footIdx < 0 || static_cast<uint32_t>(footIdx) >= boneCount)
            {
                smoothedHitWeight = glm::mix(smoothedHitWeight, 0.0f, footAlpha);
                return false;
            }

            glm::mat4 footWorldMat = entityWorldMatrix * skel.modelSpaceMatrices[footIdx];
            outAnimFootPos = glm::vec3(footWorldMat[3]);
            outAnimFootRot = ExtractWorldRotation(footWorldMat);
            dbg.valid = true;
            dbg.rayOrigin = outAnimFootPos + glm::vec3(0.0f, f.raycastHeight, 0.0f);
            float totalDist = std::max(f.raycastHeight + f.raycastDistance, 0.05f);
            dbg.rayEnd = dbg.rayOrigin + glm::vec3(0.0f, -totalDist, 0.0f);

            float targetOffsetY = 0.0f;
            float targetHitWeight = 0.0f;
            glm::quat targetGroundRot(1.0f, 0.0f, 0.0f, 0.0f);

            if (physicsWorld)
            {
                Physics::RaycastOptions opts;
                opts.origin = dbg.rayOrigin;
                opts.direction = glm::vec3(0.0f, -1.0f, 0.0f);
                opts.maxDistance = totalDist;
                opts.layerMask = f.layerMask;
                if (selfEntity != entt::null)
                    opts.ignoredEntities.push_back(selfEntity);

                Physics::RaycastResult res = physicsWorld->Raycast(opts);
                if (res.hit)
                {
                    float groundDelta = (res.point.y + f.footHeightOffset) - entityRootY;
                    if (groundDelta >= -f.maxPelvisOffset && groundDelta <= f.raycastHeight)
                    {
                        dbg.hit = true;
                        dbg.hitPoint = res.point;
                        dbg.hitNormal = (glm::length2(res.normal) > 1e-6f) ? glm::normalize(res.normal) : glm::vec3(0.0f, 1.0f, 0.0f);
                        targetOffsetY = groundDelta;
                        outRawOffsetY = groundDelta;
                        outRawHit = true;

                        const glm::vec3 up(0.0f, 1.0f, 0.0f);
                        glm::vec3 clampedNormal = dbg.hitNormal;
                        float maxSlopeRad = glm::radians(glm::clamp(f.maxFootAngleDeg, 0.0f, 89.0f));
                        float cosSlope = glm::clamp(glm::dot(up, clampedNormal), -1.0f, 1.0f);
                        float slopeAngle = std::acos(cosSlope);
                        if (slopeAngle > maxSlopeRad && slopeAngle > 1e-5f)
                        {
                            glm::vec3 axis = glm::cross(up, clampedNormal);
                            if (glm::length2(axis) > 1e-8f)
                                clampedNormal = glm::normalize(glm::angleAxis(maxSlopeRad, glm::normalize(axis)) * up);
                        }

                        targetGroundRot = SafeFromToRotation(up, clampedNormal);
                        targetHitWeight = 1.0f;
                    }
                }
            }

            smoothedOffsetY = glm::mix(smoothedOffsetY, targetOffsetY, footAlpha);
            smoothedHitWeight = glm::mix(smoothedHitWeight, targetHitWeight, footAlpha);
            smoothedGroundRot = glm::normalize(glm::slerp(smoothedGroundRot, targetGroundRot, footAlpha));
            return true;
        };

        glm::vec3 lAnimFootPos(0.0f);
        glm::vec3 rAnimFootPos(0.0f);
        glm::quat lAnimFootRot(1.0f, 0.0f, 0.0f, 0.0f);
        glm::quat rAnimFootRot(1.0f, 0.0f, 0.0f, 0.0f);
        float lRawOffsetY = 0.0f;
        float rRawOffsetY = 0.0f;
        bool lRawHit = false;
        bool rRawHit = false;
        bool hasLeft = probeFoot(lFoot, ik.runtime.leftFootOffsetY, ik.runtime.leftFootWeight, ik.runtime.leftFootGroundRot, ik.runtime.leftFootDebug, lAnimFootPos, lAnimFootRot, lRawOffsetY, lRawHit);
        bool hasRight = probeFoot(rFoot, ik.runtime.rightFootOffsetY, ik.runtime.rightFootWeight, ik.runtime.rightFootGroundRot, ik.runtime.rightFootDebug, rAnimFootPos, rAnimFootRot, rRawOffsetY, rRawHit);

        bool leftActive = hasLeft && ik.runtime.leftFootWeight > 0.001f;
        bool rightActive = hasRight && ik.runtime.rightFootWeight > 0.001f;

        float targetPelvisOffset = 0.0f;
        if (lRawHit && rRawHit)
            targetPelvisOffset = std::min({ 0.0f, lRawOffsetY, rRawOffsetY });
        else if (lRawHit)
            targetPelvisOffset = std::min(0.0f, lRawOffsetY);
        else if (rRawHit)
            targetPelvisOffset = std::min(0.0f, rRawOffsetY);

        targetPelvisOffset = glm::clamp(targetPelvisOffset, -f.maxPelvisOffset, 0.0f);
        ik.runtime.currentPelvisOffset = glm::mix(ik.runtime.currentPelvisOffset, targetPelvisOffset, pelvisAlpha);

        if ((leftActive || rightActive) && pelvisIdx >= 0 && static_cast<uint32_t>(pelvisIdx) < boneCount && std::abs(ik.runtime.currentPelvisOffset) > 1e-5f)
        {
            int32_t pelvisParent = skelAsset->GetParentIndex(static_cast<uint32_t>(pelvisIdx));
            glm::mat4 pelvisParentWorld = (pelvisParent >= 0 && static_cast<uint32_t>(pelvisParent) < boneCount)
                ? (entityWorldMatrix * skel.modelSpaceMatrices[pelvisParent])
                : entityWorldMatrix;
            glm::mat3 invParentMat3 = glm::mat3(glm::inverse(pelvisParentWorld));
            glm::vec3 worldShift(0.0f, ik.runtime.currentPelvisOffset * footEffWeight, 0.0f);
            skel.localPositions[pelvisIdx] += invParentMat3 * worldShift;
            ComputeModelMatrices(skel, *skelAsset);
        }

        auto solveLeg = [&](int32_t thighIdx, int32_t calfIdx, int32_t footIdx, const glm::vec3& animFootPos, const glm::quat& animFootRot, float offsetY, float footHitWeight, const glm::quat& groundRot, IKFootDebugInfo& dbg)
        {
            float legWeight = footEffWeight * glm::clamp(footHitWeight, 0.0f, 1.0f);
            if (legWeight <= 0.0001f)
                return;
            if (thighIdx < 0 || calfIdx < 0 || footIdx < 0)
                return;
            if (static_cast<uint32_t>(thighIdx) >= boneCount ||
                static_cast<uint32_t>(calfIdx) >= boneCount ||
                static_cast<uint32_t>(footIdx) >= boneCount)
                return;

            glm::vec3 targetPos = animFootPos + glm::vec3(0.0f, offsetY, 0.0f);
            glm::vec3 calfPos = glm::vec3((entityWorldMatrix * skel.modelSpaceMatrices[calfIdx])[3]);
            glm::vec3 polePos = calfPos + worldPoleOffset;

            dbg.targetPos = targetPos;
            dbg.polePos = polePos;

            SolveTwoBone(skel, *skelAsset, entityWorldMatrix, thighIdx, calfIdx, footIdx, targetPos, true, polePos, legWeight);

            float rotWeight = legWeight * glm::clamp(f.footRotationWeight, 0.0f, 1.0f);
            if (rotWeight > 0.0001f)
            {
                glm::quat targetFootWorldRot = glm::normalize(groundRot * animFootRot);
                int32_t footParent = skelAsset->GetParentIndex(static_cast<uint32_t>(footIdx));
                glm::mat4 footParentWorld = (footParent >= 0 && static_cast<uint32_t>(footParent) < boneCount)
                    ? (entityWorldMatrix * skel.modelSpaceMatrices[footParent])
                    : entityWorldMatrix;
                glm::quat footParentWorldRot = ExtractWorldRotation(footParentWorld);
                glm::quat desiredLocalFootRot = glm::normalize(glm::inverse(footParentWorldRot) * targetFootWorldRot);
                if (rotWeight < 0.9999f)
                    skel.localRotations[footIdx] = glm::normalize(glm::slerp(skel.localRotations[footIdx], desiredLocalFootRot, rotWeight));
                else
                    skel.localRotations[footIdx] = desiredLocalFootRot;
                ComputeModelMatrices(skel, *skelAsset);
            }
        };

        if (hasLeft)
            solveLeg(lThigh, lCalf, lFoot, lAnimFootPos, lAnimFootRot, ik.runtime.leftFootOffsetY, ik.runtime.leftFootWeight, ik.runtime.leftFootGroundRot, ik.runtime.leftFootDebug);
        if (hasRight)
            solveLeg(rThigh, rCalf, rFoot, rAnimFootPos, rAnimFootRot, ik.runtime.rightFootOffsetY, ik.runtime.rightFootWeight, ik.runtime.rightFootGroundRot, ik.runtime.rightFootDebug);
    }
    else
    {
        ik.runtime.leftFootWeight = 0.0f;
        ik.runtime.rightFootWeight = 0.0f;
        ik.runtime.leftFootDebug.valid = false;
        ik.runtime.rightFootDebug.valid = false;
    }

    for (auto& chain : ik.twoBoneChains)
    {
        if (!chain.enabled || chain.weight <= 0.0001f)
            continue;
        if (chain.rootBone.empty() || chain.midBone.empty() || chain.tipBone.empty())
            continue;

        if (scene && chain.targetEntityUUID != 0)
        {
            entt::entity targetEnt = scene->GetEntityByUUID(EntityUUID(chain.targetEntityUUID));
            if (targetEnt != entt::null && scene->GetRegistry().valid(targetEnt))
            {
                if (auto* tc = scene->GetRegistry().try_get<TransformComponent>(targetEnt))
                    chain.targetPosition = glm::vec3(tc->GetWorldMatrix()[3]);
            }
        }

        int32_t rootIdx = skelAsset->FindBoneIndex(chain.rootBone);
        int32_t midIdx = skelAsset->FindBoneIndex(chain.midBone);
        int32_t tipIdx = skelAsset->FindBoneIndex(chain.tipBone);
        RecordBoneBackup(skel, ik.runtime, rootIdx);
        RecordBoneBackup(skel, ik.runtime, midIdx);
        RecordBoneBackup(skel, ik.runtime, tipIdx);
        SolveTwoBone(
            skel, *skelAsset, entityWorldMatrix,
            rootIdx, midIdx, tipIdx,
            chain.targetPosition, chain.usePoleVector, chain.polePosition,
            globalWeight * chain.weight);
    }

    if (ik.lookAt.enabled && ik.lookAt.weight > 0.0001f && !ik.lookAt.boneName.empty())
    {
        if (scene && ik.lookAt.targetEntityUUID != 0)
        {
            entt::entity targetEnt = scene->GetEntityByUUID(EntityUUID(ik.lookAt.targetEntityUUID));
            if (targetEnt != entt::null && scene->GetRegistry().valid(targetEnt))
            {
                if (auto* tc = scene->GetRegistry().try_get<TransformComponent>(targetEnt))
                    ik.lookAt.targetPosition = glm::vec3(tc->GetWorldMatrix()[3]);
            }
        }

        int32_t boneIdx = skelAsset->FindBoneIndex(ik.lookAt.boneName);
        if (boneIdx >= 0 && static_cast<uint32_t>(boneIdx) < boneCount)
        {
            RecordBoneBackup(skel, ik.runtime, boneIdx);

            glm::vec3 fwdAxis = (glm::length2(ik.lookAt.forwardAxis) > 1e-6f)
                ? glm::normalize(ik.lookAt.forwardAxis)
                : glm::vec3(0.0f, 0.0f, 1.0f);

            glm::mat4 boneWorldMat = entityWorldMatrix * skel.modelSpaceMatrices[boneIdx];
            glm::vec3 bonePos = glm::vec3(boneWorldMat[3]);
            glm::vec3 toTarget = ik.lookAt.targetPosition - bonePos;

            glm::quat targetWorldDelta(1.0f, 0.0f, 0.0f, 0.0f);
            float distSq = glm::length2(toTarget);
            bool withinDistance = (ik.lookAt.maxDistance <= 0.0f) || (distSq <= ik.lookAt.maxDistance * ik.lookAt.maxDistance);
            if (distSq >= 1e-8f && withinDistance)
            {
                glm::quat boneWorldRot = ExtractWorldRotation(boneWorldMat);
                glm::vec3 currentFwd = glm::normalize(boneWorldRot * fwdAxis);
                glm::vec3 desiredFwd = glm::normalize(toTarget);

                float maxRad = glm::radians(glm::clamp(ik.lookAt.maxAngleDeg, 0.0f, 179.0f));
                float cosAngle = glm::clamp(glm::dot(currentFwd, desiredFwd), -1.0f, 1.0f);
                float angle = std::acos(cosAngle);
                if (angle <= maxRad)
                    targetWorldDelta = SafeFromToRotation(currentFwd, desiredFwd);
            }

            float lookAtAlpha = SmoothAlpha(ik.lookAt.smoothSpeed, dt);
            ik.runtime.currentLookAtDelta = glm::normalize(glm::slerp(ik.runtime.currentLookAtDelta, targetWorldDelta, lookAtAlpha));

            ApplyWorldRotationDelta(skel, *skelAsset, entityWorldMatrix, boneIdx, ik.runtime.currentLookAtDelta, globalWeight * ik.lookAt.weight);
            ComputeModelMatrices(skel, *skelAsset);
        }
    }
    else
    {
        ik.runtime.currentLookAtDelta = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }

    CommitModifiedBones(skel, ik.runtime);
}

}
