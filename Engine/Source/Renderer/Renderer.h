#pragma once

#include "VertexArray.h"
#include "VertexBuffer.h"
#include "ElementBuffer.h"
#include "BufferLayout.h"
#include "Texture.h"
#include "Shader.h"
#include "GLFW/glfw3.h"
#include "Core/Time.h"
#include "Skybox.h"
#include "ScreenQuad.h"
#include "ShaderManager.h"
#include "GPUResourceManager.h"
#include <memory>

namespace rv {

class Renderer
{
public:
    void Init(GLFWwindow* window);
    void StartFrame();
    void EndFrame();
    void Shutdown();

    static void DrawFullScreenQuad();
    static void DrawUnitCube();
    static GPUResourceManager& GetResourceManager();

private:
    inline static GLFWwindow* activeWindow = nullptr;
    static ScreenQuad m_ScreenQuad;
    static VertexArray s_UnitCubeVAO;
    static VertexBuffer s_UnitCubeVBO;
    static std::unique_ptr<GPUResourceManager> s_ResourceManager;
};

}
