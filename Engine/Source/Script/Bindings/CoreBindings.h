#pragma once
#include "sol/forward.hpp"

namespace rv::LuaBindings {

void RegisterCoreTypes(sol::state& lua);
void RegisterCoreSystemBindings(sol::state& lua);

}
