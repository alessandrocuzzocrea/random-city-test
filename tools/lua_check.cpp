#include <cstddef>
#include <iostream>
#include <string>

#include <sol/sol.hpp>

#include "engine_state.h"
#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/lua_game.h"

int main()
{
    sol::state lua;
    EventBus event_bus;
    GameState game_state;
    EngineState engine_state;
    BuildingDefinitions definitions;
    std::string current_mod;

    bool lua_error = false;

    event_bus.subscribe([&lua_error](const Event& event) {
        const LogMessage* log_message = dynamic_cast<const LogMessage*>(&event);

        if (log_message == nullptr) {
            return;
        }

        if (log_message->message.find("lua error") != std::string::npos) {
            std::cerr << log_message->message << '\n';
            lua_error = true;
        }
    });

    const bool initialized = init_game_lua(
        lua,
        event_bus,
        game_state,
        engine_state,
        definitions,
        current_mod);

    if (!initialized) {
        std::cerr << "lua check failed: mod scripts could not be ordered\n";
    } else if (engine_state.terrain_cells == 0) {
        std::cerr << "lua check failed: game.setTerrainSize was not called\n";
        return 1;
    } else {
        const std::size_t expected =
            static_cast<std::size_t>(engine_state.terrain_cells)
            * static_cast<std::size_t>(engine_state.terrain_cells);

        if (game_state.terrainCellData().size() != expected) {
            std::cerr
                << "lua check failed: terrain cell data was not initialized\n";
            return 1;
        }
    }

    if (!initialized || lua_error) {
        return 1;
    }

    sol::protected_function_result stats_check = lua.safe_script(
        R"lua(
local stat_keys = {
    "construction_cost",
    "total_no_occupancy",
    "empty_upkeep",
    "current_occupancy",
    "noise_pollution",
    "air_pollution",
    "happiness",
    "health",
    "education",
    "entertainment",
    "safety",
    "attractiveness",
    "fire_risk",
    "maintenance_level",
}

local buildings = game.buildings()

for i, building in ipairs(buildings) do
    for _, key in ipairs(stat_keys) do
        if type(building[key]) ~= "number" then
            error("building " .. i .. ": " .. key .. " must be a number")
        end
    end

    for _, table_key in ipairs({ "inputs", "outputs" }) do
        local recipe = building[table_key]

        if type(recipe) ~= "table" then
            error("building " .. i .. ": " .. table_key .. " must be a table")
        end

        for name, amount in pairs(recipe) do
            if type(name) ~= "string" or type(amount) ~= "number" then
                error("building " .. i .. ": " .. table_key
                    .. " must map strings to numbers")
            end
        end
    end

    if building.current_occupancy < 0
        or building.current_occupancy > building.total_no_occupancy then
        error("building " .. i .. ": current_occupancy is out of range")
    end
end

local grid = game.powerGrid()

if type(grid.production) ~= "number"
    or type(grid.consumption) ~= "number"
    or type(grid.satisfaction) ~= "number"
    or type(grid.powered) ~= "boolean" then
    error("powerGrid: production, consumption, satisfaction must be numbers and powered must be a boolean")
end
)lua",
        sol::script_pass_on_error);

    if (!stats_check.valid()) {
        const sol::error error = stats_check;

        std::cerr << "lua check failed: " << error.what() << '\n';
        return 1;
    }

    std::cout << "lua check: data scripts loaded cleanly\n";
    return 0;
}
