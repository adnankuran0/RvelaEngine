#include "editorpch.h"
#include "rvelapch.h"
#include "OutlinePass.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/Renderer.h"
#include "Scene/Scene.h"
#include "Scene/Components.h"
#include "Renderer/RenderContext.h"

using namespace rv;

void OutlinePass::Init(const RenderContext& ctx, RenderFrame& frame)
{

}

void OutlinePass::Execute(const RenderContext& ctx, RenderFrame& frame) {
    if (!m_HasSelection || (ctx.scene->GetState() != SceneState::EDIT && ctx.scene->GetState() != SceneState::PAUSE))
        return;

    auto* maskRes = frame.registry.Get(RenderTargetID::SelectedEntityMask);
    auto* finalFboRes = frame.registry.Get(RenderTargetID::FinalFramebuffer);

    if (!maskRes || !finalFboRes)
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, finalFboRes->id);
    glViewport(0, 0, ctx.viewportWidth, ctx.viewportHeight);

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    Shader& shader = ShaderManager::Get("Outline");
    shader.use();
    glBindTextureUnit(0, maskRes->id);

    Renderer::DrawFullScreenQuad();

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
