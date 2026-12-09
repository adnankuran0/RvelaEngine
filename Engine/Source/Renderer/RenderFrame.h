#pragma once
#include "RenderCommand.h"
#include "RenderResource.h"
#include "RenderStateCache.h"
#include "InstanceBatchBuffer.h"
#include <algorithm>
#include <vector>

namespace rv {

struct RenderFrame
{
public:
    std::vector<RenderCommand> opaqueCommands;
    std::vector<SkeletalRenderCommand> skeletalOpaqueCommands;
    std::vector<RenderCommand> shadowOpaqueCommands;
    std::vector<SkeletalRenderCommand> shadowSkeletalOpaqueCommands;
    std::vector<RenderCommand> transparentCommands;
    std::vector<SkeletalRenderCommand> skeletalTransparentCommands;
    std::vector<ParticleRenderCommand> particleCommands;
    std::vector<DecalRenderCommand> decalCommands;
    std::vector<TerrainRenderCommand> terrainCommands;

    RenderTargetPool registry;
    RenderStateCache stateCache;
    InstanceBatchBuffer instanceBuffer;
    std::vector<GPUInstanceData> instanceScratch;

    void SortCommands()
    {
        std::sort(opaqueCommands.begin(), opaqueCommands.end(),
            [](const RenderCommand& a, const RenderCommand& b) { return a.sortKey < b.sortKey; });

        std::sort(skeletalOpaqueCommands.begin(), skeletalOpaqueCommands.end(),
            [](const SkeletalRenderCommand& a, const SkeletalRenderCommand& b) { return a.sortKey < b.sortKey; });

        std::sort(shadowOpaqueCommands.begin(), shadowOpaqueCommands.end(),
            [](const RenderCommand& a, const RenderCommand& b) { return a.sortKey < b.sortKey; });

        std::sort(shadowSkeletalOpaqueCommands.begin(), shadowSkeletalOpaqueCommands.end(),
            [](const SkeletalRenderCommand& a, const SkeletalRenderCommand& b) { return a.sortKey < b.sortKey; });

        std::sort(transparentCommands.begin(), transparentCommands.end(),
            [](const RenderCommand& a, const RenderCommand& b) { return a.distanceToCamera > b.distanceToCamera; });

        std::sort(skeletalTransparentCommands.begin(), skeletalTransparentCommands.end(),
            [](const SkeletalRenderCommand& a, const SkeletalRenderCommand& b) { return a.distanceToCamera > b.distanceToCamera; });

        std::sort(decalCommands.begin(), decalCommands.end(),
            [](const DecalRenderCommand& a, const DecalRenderCommand& b) {
                if (a.renderOrder != b.renderOrder)
                    return a.renderOrder < b.renderOrder;
                return a.distanceToCamera > b.distanceToCamera;
            });
    }

private:
    friend class RenderPipeline;
    void Reset()
    {
        opaqueCommands.clear();
        skeletalOpaqueCommands.clear();
        shadowOpaqueCommands.clear();
        shadowSkeletalOpaqueCommands.clear();
        transparentCommands.clear();
        skeletalTransparentCommands.clear();
        particleCommands.clear();
        decalCommands.clear();
        terrainCommands.clear();
        instanceScratch.clear();
        stateCache.Reset();
    }
};

}
