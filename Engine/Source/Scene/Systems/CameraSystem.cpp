#include "rvelapch.h"
#include "CameraSystem.h"
#include "Scene/Scene.h"
#include "Scene/Entity.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/TransformComponent.h"

using namespace rv;

Camera* CameraSystem::GetActiveCamera()
{
    for (auto& e : m_Scene.GetRegistry().view<CameraComponent>())
    {
        if (!m_Scene.IsEntityActive(e))
            continue;

        auto& camComp = m_Scene.GetComponent<CameraComponent>(e);
        if (camComp.isActive)
        {
            auto& camera = camComp.camera;
            auto& transformComp = m_Scene.GetComponent<TransformComponent>(e);
            camera.Position = transformComp.GetWorldPosition();
            camera.Front = transformComp.GetForward();
            camera.Right = transformComp.GetRight();

            

            return &camera;
        }
    }

    return nullptr;
}
