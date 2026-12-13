#pragma once
#include "../RenderPass.h"
#include "GLAD/gl.h"
#include <glm/glm.hpp>

namespace rv {

class VolumetricFogPass : public RenderPass
{
public:
    ~VolumetricFogPass() override;

    const char* GetName() const override { return "VolumetricFogPass"; }
    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
    void CreateVolumeTextures(int x, int y, int z);
    void DestroyVolumeTextures();

    GLuint m_ScatteringVolume[2] = { 0, 0 };
    GLuint m_IntegratedVolume = 0;
    int m_GridX = 0;
    int m_GridY = 0;
    int m_GridZ = 0;

    glm::mat4 m_PrevView{ 1.0f };
    glm::mat4 m_PrevViewProj{ 1.0f };
    bool m_HistoryValid = false;
    int m_HistoryIndex = 0;
    uint32_t m_FrameIndex = 0;
};

}
