#pragma once
#include <glm/glm.hpp>
#include <cstdint>

namespace rv {
class Shader;
struct RenderContext;
struct RenderFrame;
struct TerrainTreePrototype;
namespace Impostors {
    struct Quality { int side, grid, levels, mib; };
    inline constexpr Quality presets[] = {
        {64, 8, 7, 4}, {128, 8, 8, 16}, {256, 8, 9, 64}, {192, 12, 8, 81}
    };
    inline constexpr int budgetMiB = 128;
    void Prepare(const RenderContext& ctx, RenderFrame& frame);
    void Clear();
    uint64_t Revision();
    bool Ready(const TerrainTreePrototype& proto);
    float MeshFade(float distance, float start);
    void Submit(const TerrainTreePrototype& proto, const glm::mat4& model, uint32_t entity,
        float meshFade, float visibility, bool receiveShadows);
    enum class Group { Fast, Parallax, Depth, All };
    inline constexpr Group groups[] = { Group::Fast, Group::Parallax, Group::Depth };
    bool HasDraws(Group group = Group::All);
    void Draw(Shader& shader, RenderFrame& frame, bool lighting, Group group);
}
}
