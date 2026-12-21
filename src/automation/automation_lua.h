#pragma once

#include <sol/sol.hpp>

struct AutomationContext;

void register_automation_lua(sol::state& lua, AutomationContext& ctx);
