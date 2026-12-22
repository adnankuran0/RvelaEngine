#pragma once

#include "EditorPanel.h"
#include "Asset/AssetUUID.h"
#include "Core/Ref.h"
#include "Scene/EntityUUID.h"
#include <entt/entt.h>

namespace rv {

class Engine;
class Scene;
class TerrainAsset;
enum class TerrainToolTab : int;

class TerrainPanel : public EditorPanel
{
public:
    TerrainPanel();

    void OpenForTerrain(EntityUUID terrain);
    entt::entity Draw(Engine* engine);

private:
    entt::entity DrawContents(Scene& scene);
    void DrawWorkspace(Scene& scene, const Ref<TerrainAsset>& asset);

    EntityUUID m_Target = 0;
    EntityUUID m_LastBrushTarget = 0;
    AssetUUID m_LastBrushAsset = AssetUUID::Invalid();
    TerrainToolTab m_SelectedTool;
    bool m_FocusRequested = false;
};

}
