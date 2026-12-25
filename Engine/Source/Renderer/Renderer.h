#pragma once

struct GLFWwindow;

namespace rv {

class GPUResourceManager;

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
};

}
