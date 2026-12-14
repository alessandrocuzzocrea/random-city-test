#pragma once

#include <string>

#include <sol/sol.hpp>

class EventBus;
class GameState;
class BuildingDefinitions;
struct EngineState;

// Registers the `game`/`engine` Lua API, resolves mod order, loads building
// definitions and every mod's main.lua. Returns false when mod ordering fails.
bool init_game_lua(
    sol::state& lua,
    EventBus& event_bus,
    GameState& game_state,
    EngineState& engine_state,
    BuildingDefinitions& definitions,
    std::string& current_mod
);
