#pragma once
#include "sol/forward.hpp"

namespace rv::LuaBindings {

void RegisterComponents(sol::state& lua);
void RegisterRenderingComponents(sol::state& lua);
void RegisterEffectsComponents(sol::state& lua);
void RegisterTerrainComponents(sol::state& lua);

}
