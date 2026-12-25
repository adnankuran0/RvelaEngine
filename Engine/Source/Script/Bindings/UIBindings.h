#pragma once

#include "sol/forward.hpp"

namespace rv::LuaBindings {

void RegisterUIComponents(sol::state& lua);
void RegisterUIControlBindings(sol::state& lua);

}
