#pragma once
#include "Renderer/RenderPass.h"
#include "Renderer/FrameBuffer.h"

namespace rv {

class GeometryPass : public RenderPass
{
public:
	const char* GetName() const override { return "GeometryPass"; }
	~GeometryPass();
	void Execute(const RenderContext& ctx, RenderFrame& frame) override;
	void Init(const RenderContext& ctx, RenderFrame& frame) override;
	void OnResize(uint32_t width, uint32_t height, RenderFrame& frame) override;

private:
	void BuildHiZPyramid(GLuint depthTex, uint32_t depthWidth, uint32_t depthHeight);
	GLuint o_Normal = 0;
	GLuint o_Depth = 0;
	GLuint o_Metallic = 0;
	GLuint o_Roughness = 0;
	GLuint m_HiZTexture = 0;
	uint32_t m_HiZWidth = 0;
	uint32_t m_HiZHeight = 0;
	int m_HiZMipCount = 0;
	Framebuffer m_GBuffer;
};

}
