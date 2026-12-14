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
    }

    if (!initialized || lua_error) {
        return 1;
    }

    std::cout << "lua check: data scripts loaded cleanly\n";
    return 0;
}
