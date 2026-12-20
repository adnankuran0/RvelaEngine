#include "rvelapch.h"
#include "Animation/SpringBoneSolver.h"
#include "Scene/Components/SkeletonComponent.h"
#include "Asset/Types/SkeletonAsset.h"
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace rv {

namespace {

struct ResolvedCollider
{
    SpringColliderType type = SpringColliderType::Sphere;
    glm::vec3 p0{ 0.0f };
    glm::vec3 p1{ 0.0f };
    float radius = 0.1f;
};

float MaxAxisScale(const glm::mat4& m)
{
    float sx = glm::length(glm::vec3(m[0]));
    float sy = glm::length(glm::vec3(m[1]));
    float sz = glm::length(glm::vec3(m[2]));
    return std::max({ sx, sy, sz, 1e-4f });
}

glm::quat ExtractWorldRotation(const glm::mat4& m)
{
    glm::vec3 c0 = glm::vec3(m[0]);
    glm::vec3 c1 = glm::vec3(m[1]);
    glm::vec3 c2 = glm::vec3(m[2]);

    float l0 = glm::length(c0);
    float l1 = glm::length(c1);
    float l2 = glm::length(c2);

    if (l0 > 1e-5f) c0 /= l0; else c0 = glm::vec3(1.0f, 0.0f, 0.0f);
    if (l1 > 1e-5f) c1 /= l1; else c1 = glm::vec3(0.0f, 1.0f, 0.0f);
    if (l2 > 1e-5f) c2 /= l2; else c2 = glm::vec3(0.0f, 0.0f, 1.0f);

    glm::mat3 rotMat(c0, c1, c2);
    return glm::normalize(glm::quat_cast(rotMat));
}

glm::quat SafeFromToRotation(const glm::vec3& fromDir, const glm::vec3& toDir)
{
    float d = glm::clamp(glm::dot(fromDir, toDir), -1.0f, 1.0f);
    if (d > 0.99999f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    if (d < -0.99999f)
    {
        glm::vec3 axis = glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), fromDir);
        if (glm::length2(axis) < 1e-6f)
            axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), fromDir);
        axis = glm::normalize(axis);
        return glm::angleAxis(glm::pi<float>(), axis);
    }

    glm::vec3 axis = glm::cross(fromDir, toDir);
    float s = std::sqrt((1.0f + d) * 2.0f);
    float invS = 1.0f / s;
    return glm::normalize(glm::quat(s * 0.5f, axis.x * invS, axis.y * invS, axis.z * invS));
}

bool QuatNearlyEqual(const glm::quat& a, const glm::quat& b, float eps = 1e-5f)
{
    return std::abs(glm::dot(a, b)) >= (1.0f - eps);
}

bool Vec3NearlyEqual(const glm::vec3& a, const glm::vec3& b, float eps = 1e-5f)
{
    return glm::length2(a - b) <= eps * eps;
}

void ClosestPointsSegments(
    const glm::vec3& a0, const glm::vec3& a1,
    const glm::vec3& b0, const glm::vec3& b1,
    float& outS, float& outT,
    glm::vec3& outPtA, glm::vec3& outPtB)
{
    glm::vec3 d1 = a1 - a0;
    glm::vec3 d2 = b1 - b0;
    glm::vec3 r = a0 - b0;
    float a = glm::dot(d1, d1);
    float e = glm::dot(d2, d2);
    float f = glm::dot(d2, r);

    if (a <= 1e-6f && e <= 1e-6f)
    {
        outS = 0.0f;
        outT = 0.0f;
        outPtA = a0;
        outPtB = b0;
        return;
    }

    if (a <= 1e-6f)
    {
        outS = 0.0f;
        outT = glm::clamp(f / e, 0.0f, 1.0f);
    }
    else
    {
        float c = glm::dot(d1, r);
        if (e <= 1e-6f)
        {
            outT = 0.0f;
            outS = glm::clamp(-c / a, 0.0f, 1.0f);
        }
        else
        {
            float b = glm::dot(d1, d2);
            float denom = a * e - b * b;

            if (denom > 1e-6f)
                outS = glm::clamp((b * f - c * e) / denom, 0.0f, 1.0f);
            else
                outS = 0.0f;

            outT = (b * outS + f) / e;
            if (outT < 0.0f)
            {
                outT = 0.0f;
                outS = glm::clamp(-c / a, 0.0f, 1.0f);
            }
            else if (outT > 1.0f)
            {
                outT = 1.0f;
                outS = glm::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }

    outPtA = a0 + d1 * outS;
    outPtB = b0 + d2 * outT;
}

void ResolveColliders(
    const glm::vec3& originWorld,
    glm::vec3& tipWorldPos,
    float worldBoneLen,
    float boneColRadius,
    const std::vector<ResolvedCollider>& colliders)
{
    for (const auto& col : colliders)
    {
        float minDist = col.radius + boneColRadius;
        float boneT = 1.0f;
        glm::vec3 closestOnBone = tipWorldPos;
        glm::vec3 closestOnCol = col.p0;

        if (col.type == SpringColliderType::Sphere)
        {
            glm::vec3 seg = tipWorldPos - originWorld;
            float segLen2 = glm::length2(seg);
            boneT = (segLen2 > 1e-6f)
                ? glm::clamp(glm::dot(col.p0 - originWorld, seg) / segLen2, 0.0f, 1.0f)
                : 1.0f;
            closestOnBone = originWorld + seg * boneT;
            closestOnCol = col.p0;
        }
        else
        {
            float colU = 0.0f;
            ClosestPointsSegments(originWorld, tipWorldPos, col.p0, col.p1, boneT, colU, closestOnBone, closestOnCol);
        }

        glm::vec3 diff = closestOnBone - closestOnCol;
        float dist2 = glm::length2(diff);
        if (dist2 < minDist * minDist)
        {
            float dist = std::sqrt(dist2);
            glm::vec3 dir = (dist > 1e-5f) ? (diff / dist) : glm::vec3(0.0f, 1.0f, 0.0f);
            float pen = minDist - dist;
            tipWorldPos += dir * (pen / std::max(boneT, 0.25f));

            glm::vec3 newVec = tipWorldPos - originWorld;
            float newLen = glm::length(newVec);
            if (newLen > 1e-5f)
                tipWorldPos = originWorld + (newVec / newLen) * worldBoneLen;
        }
    }
}

void RestoreBasePoses(SkeletonComponent& skel)
{
    for (const auto& bs : skel.springBoneState.boneStates)
    {
        if (!bs.initialized || bs.boneIndex < 0)
            continue;
        uint32_t bIdx = static_cast<uint32_t>(bs.boneIndex);
        if (bIdx >= skel.localPositions.size() || bIdx >= skel.localRotations.size())
            continue;

        if (Vec3NearlyEqual(skel.localPositions[bIdx], bs.lastOutputPos))
            skel.localPositions[bIdx] = bs.baseLocalPos;
        if (QuatNearlyEqual(skel.localRotations[bIdx], bs.lastOutputRot))
            skel.localRotations[bIdx] = bs.baseLocalRot;
    }
}

void RebuildBoneStates(SkeletonComponent& skel, const SkeletonAsset& skelAsset)
{
    RestoreBasePoses(skel);

    const auto& profile = skelAsset.GetSpringBoneProfile();
    auto& state = skel.springBoneState;
    state.boneStates.clear();
    state.profileVersion = skelAsset.GetSpringBoneProfileVersion();

    const uint32_t boneCount = skelAsset.GetBoneCount();
    if (boneCount == 0 || profile.groups.empty())
        return;

    std::vector<int32_t> boneToGroup(boneCount, -1);
    std::vector<int32_t> rootOfBone(boneCount, -1);
    std::vector<int32_t> depthOfBone(boneCount, 0);
    std::vector<int32_t> maxDepthForRoot(boneCount, 0);

    for (int32_t grpIdx = 0; grpIdx < static_cast<int32_t>(profile.groups.size()); ++grpIdx)
    {
        const auto& grp = profile.groups[grpIdx];
        if (!grp.enabled || grp.bonePattern.empty())
            continue;

        for (uint32_t i = 0; i < boneCount; ++i)
        {
            if (SpringBoneGroup::MatchBonePattern(grp.bonePattern, skelAsset.GetBoneName(i)))
            {
                boneToGroup[i] = grpIdx;
                rootOfBone[i] = static_cast<int32_t>(i);
                depthOfBone[i] = 0;
            }
        }
    }

    for (int32_t grpIdx = 0; grpIdx < static_cast<int32_t>(profile.groups.size()); ++grpIdx)
    {
        const auto& grp = profile.groups[grpIdx];
        if (!grp.enabled || !grp.includeChildren || grp.bonePattern.empty())
            continue;

        std::vector<uint8_t> inSubtree(boneCount, 0);
        for (uint32_t i = 0; i < boneCount; ++i)
        {
            if (boneToGroup[i] == grpIdx)
            {
                inSubtree[i] = 1;
            }
            else
            {
                int32_t parentIdx = skelAsset.GetParentIndex(i);
                if (parentIdx >= 0 && inSubtree[parentIdx])
                {
                    inSubtree[i] = 1;
                    if (boneToGroup[i] < 0)
                    {
                        boneToGroup[i] = grpIdx;
                        rootOfBone[i] = rootOfBone[parentIdx];
                        depthOfBone[i] = depthOfBone[parentIdx] + 1;
                    }
                }
            }
        }
    }

    for (uint32_t i = 0; i < boneCount; ++i)
    {
        int32_t r = rootOfBone[i];
        if (r >= 0 && static_cast<uint32_t>(r) < boneCount)
            maxDepthForRoot[r] = std::max(maxDepthForRoot[r], depthOfBone[i]);
    }

    std::vector<int32_t> firstChild(boneCount, -1);
    for (uint32_t i = 0; i < boneCount; ++i)
    {
        int32_t parentIdx = skelAsset.GetParentIndex(i);
        if (parentIdx >= 0 && static_cast<uint32_t>(parentIdx) < boneCount && firstChild[parentIdx] < 0)
            firstChild[parentIdx] = static_cast<int32_t>(i);
    }

    for (uint32_t i = 0; i < boneCount; ++i)
    {
        int32_t grpIdx = boneToGroup[i];
        if (grpIdx < 0)
            continue;

        const auto& grp = profile.groups[grpIdx];
        SpringBoneRuntimeState bs;
        bs.boneIndex = static_cast<int32_t>(i);
        bs.groupIndex = grpIdx;

        int32_t r = rootOfBone[i];
        if (r >= 0 && maxDepthForRoot[r] > 0)
            bs.normalizedDepth = static_cast<float>(depthOfBone[i]) / static_cast<float>(maxDepthForRoot[r]);
        else
            bs.normalizedDepth = 0.0f;

        int32_t childIdx = firstChild[i];
        if (childIdx >= 0)
        {
            glm::vec3 childPos = skelAsset.GetBindPosition(static_cast<uint32_t>(childIdx));
            float len = glm::length(childPos);
            if (len > 1e-4f)
            {
                bs.localTipDir = childPos / len;
                bs.boneLength = len;
            }
            else
            {
                bs.localTipDir = glm::vec3(0.0f, 1.0f, 0.0f);
                bs.boneLength = std::max(grp.tipLength, 0.01f);
            }
        }
        else
        {
            glm::vec3 selfPos = skelAsset.GetBindPosition(i);
            float len = glm::length(selfPos);
            bs.localTipDir = (len > 1e-4f) ? (selfPos / len) : glm::vec3(0.0f, 1.0f, 0.0f);
            bs.boneLength = std::max(grp.tipLength, 0.01f);
        }

        state.boneStates.push_back(bs);
    }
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

}

void SpringBoneSolver::Update(
    SkeletonComponent& skel,
    const glm::mat4& entityWorldMatrix,
    float dt,
    const SpringBoneEvalSettings& settings)
{
    if (!skel.isInitialized || dt <= 0.0f)
        return;

    if (!settings.enabled || settings.weight <= 0.0001f)
    {
        if (!skel.springBoneState.boneStates.empty())
        {
            RestoreBasePoses(skel);
            skel.springBoneState.Reset();
        }
        return;
    }

    auto skelAsset = skel.GetSkeleton();
    if (!skelAsset || !skelAsset->IsValid())
        return;

    const auto& profile = skelAsset->GetSpringBoneProfile();
    if (!profile.enabled || profile.groups.empty())
    {
        if (!skel.springBoneState.boneStates.empty())
        {
            RestoreBasePoses(skel);
            skel.springBoneState.Reset();
        }
        return;
    }

    uint32_t boneCount = skelAsset->GetBoneCount();
    if (skel.localPositions.size() != boneCount ||
        skel.localRotations.size() != boneCount ||
        skel.localScales.size() != boneCount)
        return;

    if (skel.springBoneState.profileVersion != skelAsset->GetSpringBoneProfileVersion())
        RebuildBoneStates(skel, *skelAsset);

    if (skel.springBoneState.boneStates.empty())
        return;

    const float evalWeight = glm::clamp(settings.weight, 0.0f, 1.0f);

    for (auto& bs : skel.springBoneState.boneStates)
    {
        uint32_t bIdx = static_cast<uint32_t>(bs.boneIndex);
        if (!bs.initialized)
        {
            bs.baseLocalPos = skel.localPositions[bIdx];
            bs.baseLocalRot = skel.localRotations[bIdx];
            bs.lastOutputPos = bs.baseLocalPos;
            bs.lastOutputRot = bs.baseLocalRot;
        }
        else
        {
            if (!Vec3NearlyEqual(skel.localPositions[bIdx], bs.lastOutputPos))
                bs.baseLocalPos = skel.localPositions[bIdx];
            else
                skel.localPositions[bIdx] = bs.baseLocalPos;

            if (!QuatNearlyEqual(skel.localRotations[bIdx], bs.lastOutputRot))
                bs.baseLocalRot = skel.localRotations[bIdx];
            else
                skel.localRotations[bIdx] = bs.baseLocalRot;
        }
    }

    ComputeModelMatrices(skel, *skelAsset);

    std::vector<ResolvedCollider> resolvedColliders;
    resolvedColliders.reserve(profile.colliders.size());
    for (const auto& col : profile.colliders)
    {
        if (!col.enabled || col.radius <= 0.0f)
            continue;

        glm::mat4 colWorldMat = entityWorldMatrix;
        if (!col.boneName.empty())
        {
            int32_t colBoneIdx = skelAsset->FindBoneIndex(col.boneName);
            if (colBoneIdx >= 0 && static_cast<uint32_t>(colBoneIdx) < boneCount)
                colWorldMat = entityWorldMatrix * skel.modelSpaceMatrices[colBoneIdx];
        }

        float scale = MaxAxisScale(colWorldMat);
        ResolvedCollider rc;
        rc.type = col.type;
        rc.p0 = glm::vec3(colWorldMat * glm::vec4(col.offset, 1.0f));
        rc.p1 = glm::vec3(colWorldMat * glm::vec4(col.endOffset, 1.0f));
        rc.radius = col.radius * scale;
        resolvedColliders.push_back(rc);
    }

    float clampedDt = std::min(dt, 0.1f);
    constexpr float maxSubStep = 1.0f / 60.0f;
    int steps = std::clamp(static_cast<int>(std::ceil(clampedDt / maxSubStep)), 1, 4);
    float subDt = clampedDt / static_cast<float>(steps);
    float entityScale = MaxAxisScale(entityWorldMatrix);

    for (int step = 0; step < steps; ++step)
    {
        bool isFinalStep = (step == steps - 1);

        for (auto& bs : skel.springBoneState.boneStates)
        {
            uint32_t bIdx = static_cast<uint32_t>(bs.boneIndex);
            const auto& grp = profile.groups[bs.groupIndex];
            int32_t parentIdx = skelAsset->GetParentIndex(bIdx);

            glm::mat4 parentWorldMat = (parentIdx >= 0 && parentIdx < static_cast<int32_t>(boneCount))
                ? (entityWorldMatrix * skel.modelSpaceMatrices[parentIdx])
                : entityWorldMatrix;

            glm::mat4 animLocalMat =
                glm::translate(glm::mat4(1.0f), bs.baseLocalPos) *
                glm::mat4_cast(bs.baseLocalRot) *
                glm::scale(glm::mat4(1.0f), skel.localScales[bIdx]);

            glm::mat4 animBoneWorldMat = parentWorldMat * animLocalMat;
            glm::vec3 originWorld = glm::vec3(animBoneWorldMat[3]);
            glm::vec3 targetTipWorld = glm::vec3(animBoneWorldMat * glm::vec4(bs.localTipDir * bs.boneLength, 1.0f));

            glm::vec3 targetVec = targetTipWorld - originWorld;
            float worldBoneLen = glm::length(targetVec);
            if (worldBoneLen < 1e-5f)
                continue;
            glm::vec3 targetDir = targetVec / worldBoneLen;

            if (!bs.initialized)
            {
                bs.tipWorldPos = targetTipWorld;
                bs.velocity = glm::vec3(0.0f);
                bs.prevOriginWorld = originWorld;
                bs.posOffsetWorld = glm::vec3(0.0f);
                bs.posVelocityWorld = glm::vec3(0.0f);
                bs.initialized = true;
                continue;
            }

            float effStiffness = std::max(0.0f,
                grp.stiffness * glm::mix(1.0f, grp.tipStiffnessScale, bs.normalizedDepth) * settings.stiffnessScale);
            float effGravity = grp.gravity * settings.gravityScale;
            float inertia = glm::clamp(grp.inertia, 0.0f, 1.0f);

            glm::vec3 originDelta = originWorld - bs.prevOriginWorld;
            bs.prevOriginWorld = originWorld;

            if (grp.allowStretch && grp.maxStretch > 0.0f)
            {
                bs.posOffsetWorld -= originDelta * inertia;

                glm::vec3 posAccel = -bs.posOffsetWorld * effStiffness - bs.posVelocityWorld * grp.damping + settings.externalForce * 0.25f;
                posAccel.y -= effGravity * 0.25f;
                bs.posVelocityWorld += posAccel * subDt;
                bs.posOffsetWorld += bs.posVelocityWorld * subDt;

                float maxWorldStretch = grp.maxStretch * entityScale;
                float offLen = glm::length(bs.posOffsetWorld);
                if (offLen > maxWorldStretch)
                    bs.posOffsetWorld = (bs.posOffsetWorld / offLen) * maxWorldStretch;
            }
            else
            {
                bs.posOffsetWorld = glm::vec3(0.0f);
                bs.posVelocityWorld = glm::vec3(0.0f);
            }

            if (inertia < 1.0f)
                bs.tipWorldPos += originDelta * (1.0f - inertia);

            glm::vec3 disp = targetTipWorld - bs.tipWorldPos;
            glm::vec3 accel = disp * effStiffness - bs.velocity * grp.damping + settings.externalForce;
            accel.y -= effGravity;

            bs.velocity += accel * subDt;
            glm::vec3 prevTip = bs.tipWorldPos;
            bs.tipWorldPos += bs.velocity * subDt;

            glm::vec3 simVec = bs.tipWorldPos - originWorld;
            float simLen = glm::length(simVec);
            glm::vec3 simDir = (simLen > 1e-5f) ? (simVec / simLen) : targetDir;

            float maxRad = glm::radians(glm::clamp(grp.maxAngleDeg, 0.0f, 179.0f));
            float cosAngle = glm::clamp(glm::dot(targetDir, simDir), -1.0f, 1.0f);
            float angle = std::acos(cosAngle);
            if (angle > maxRad)
            {
                glm::vec3 axis = glm::cross(targetDir, simDir);
                float axisLen = glm::length(axis);
                if (axisLen > 1e-5f)
                {
                    axis /= axisLen;
                    simDir = glm::normalize(glm::angleAxis(maxRad, axis) * targetDir);
                }
            }

            bs.tipWorldPos = originWorld + simDir * worldBoneLen;

            if (grp.collisionRadius > 0.0f && !resolvedColliders.empty())
            {
                ResolveColliders(originWorld, bs.tipWorldPos, worldBoneLen, grp.collisionRadius * entityScale, resolvedColliders);
                glm::vec3 colVec = bs.tipWorldPos - originWorld;
                float colLen = glm::length(colVec);
                simDir = (colLen > 1e-5f) ? (colVec / colLen) : targetDir;
                bs.tipWorldPos = originWorld + simDir * worldBoneLen;
            }

            if (subDt > 1e-6f)
                bs.velocity = (bs.tipWorldPos - prevTip) / subDt * 0.98f;

            glm::quat worldDelta = SafeFromToRotation(targetDir, simDir);
            glm::quat parentWorldRot = ExtractWorldRotation(parentWorldMat);
            glm::quat localDelta = glm::normalize(glm::inverse(parentWorldRot) * worldDelta * parentWorldRot);
            glm::quat simLocalRot = glm::normalize(localDelta * bs.baseLocalRot);

            glm::vec3 simLocalPos = bs.baseLocalPos;
            if (grp.allowStretch && glm::length2(bs.posOffsetWorld) > 1e-10f)
            {
                glm::mat3 invParentMat3 = glm::mat3(glm::inverse(parentWorldMat));
                simLocalPos += invParentMat3 * bs.posOffsetWorld;
            }

            glm::quat newLocalRot = (evalWeight < 0.9999f)
                ? glm::slerp(bs.baseLocalRot, simLocalRot, evalWeight)
                : simLocalRot;
            glm::vec3 newLocalPos = (evalWeight < 0.9999f)
                ? glm::mix(bs.baseLocalPos, simLocalPos, evalWeight)
                : simLocalPos;

            glm::mat4 newLocalMat =
                glm::translate(glm::mat4(1.0f), newLocalPos) *
                glm::mat4_cast(newLocalRot) *
                glm::scale(glm::mat4(1.0f), skel.localScales[bIdx]);

            if (parentIdx >= 0 && parentIdx < static_cast<int32_t>(boneCount))
                skel.modelSpaceMatrices[bIdx] = skel.modelSpaceMatrices[parentIdx] * newLocalMat;
            else
                skel.modelSpaceMatrices[bIdx] = newLocalMat;

            if (isFinalStep)
            {
                skel.localRotations[bIdx] = newLocalRot;
                skel.localPositions[bIdx] = newLocalPos;
                bs.lastOutputRot = newLocalRot;
                bs.lastOutputPos = newLocalPos;
            }
        }
    }
}

}
