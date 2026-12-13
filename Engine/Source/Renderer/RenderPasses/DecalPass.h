#pragma once
#include "../RenderPass.h"
#include "Renderer/RenderFrame.h"

namespace rv {

class DecalPass : public RenderPass
{
public:
	const char* GetName() const override { return "DecalPass"; }
    DecalPass() = default;
    ~DecalPass() override;

    void Init(const RenderContext& ctx, RenderFrame& frame) override;
    void Execute(const RenderContext& ctx, RenderFrame& frame) override;

private:
    struct alignas(16) DecalInstanceData
    {
        glm::mat4 model;
        glm::mat4 invModel;
        glm::vec4 color;
        glm::vec4 params0; // x: opacity, y: angleCutoff, z: upperFade, w: lowerFade
        glm::vec4 params1; // x: fadeStart, y: fadeEnd, z: roughness, w: metallic
        glm::vec4 params2; // x: normalStrength, y: hasNormalMap, z: hasRoughnessMap, w: 0
        glm::vec4 flags;   // x: hasTexture, y: lit, z: receiveShadows, w: distanceFade
    };

    struct DecalBatch
    {
        GLuint textureID = 0;
        GLuint normalTextureID = 0;
        GLuint roughnessTextureID = 0;
        unsigned int samplerID = 0;
        uint32_t offset = 0;
        uint32_t count = 0;
    };

    GLuint m_CubeVAO = 0;
    GLuint m_CubeVBO = 0;
    GLuint m_InstanceSSBO = 0;
    size_t m_SSBOCapacity = 0;

    std::vector<DecalInstanceData> m_InstanceData;
    std::vector<DecalBatch> m_Batches;
};

}
