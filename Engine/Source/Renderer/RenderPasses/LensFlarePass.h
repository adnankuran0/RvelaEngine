#pragma once
#include "Renderer/RenderPass.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Framebuffer.h"
#include "GLAD/gl.h"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>

namespace rv {

struct FlareLightGPU
{
    glm::vec2 uv;
    float depth;
    float scale;
    glm::vec3 color;
    uint32_t lightID;
    float edgeFade;
    float isDirectional;
    uint32_t slotIndex;
    float _pad;
};

struct FlareVisibilityGPU
{
    uint32_t lightID;
    float visibility;
    float _pad0;
    float _pad1;
};

class LensFlarePass : public RenderPass
{
public:
    static constexpr uint32_t MaxFlareLights = 16;
    static constexpr uint32_t MaxVisibilitySlots = 32;

    const char* GetName() const override { return "LensFlarePass"; }
    ~LensFlarePass() override;
    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;
    void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
    uint32_t GetOrAllocateSlot(uint32_t lightID);

private:
    Framebuffer m_Framebuffer;
    GLuint m_LightSSBO = 0;
    GLuint m_VisibilitySSBO = 0;
    std::array<uint32_t, MaxVisibilitySlots> m_SlotLightIDs{};
    uint32_t m_NextEvictSlot = 0;
};

}
