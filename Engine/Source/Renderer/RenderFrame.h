#pragma once
#include "RenderCommand.h"
#include "RenderResource.h"
#include "RenderStateCache.h"
#include "InstanceBatchBuffer.h"
#include <vector>

namespace rv {

struct RenderStats
{
    uint32_t drawCalls = 0;
    uint32_t triangles = 0;
    uint32_t vertices = 0;
    uint32_t meshCount = 0;
    uint32_t skeletalMeshCount = 0;
    uint32_t particleCount = 0;
    uint32_t decalCount = 0;

    void RecordDraw(uint32_t indexCount, uint32_t instanceCount = 1) noexcept
    {
        drawCalls++;
        triangles += (indexCount / 3) * instanceCount;
        vertices += indexCount * instanceCount;
    }
};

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
    RenderStats stats;
    bool hasSubsurfaceScattering = false;

    void SortCommands();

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
        stats = {};
        hasSubsurfaceScattering = false;
        stateCache.Reset();
    }
};

}
