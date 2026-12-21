#include "game/lua_game.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine_state.h"
#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/power_grid.h"

namespace
{
constexpr const char* MAPS_ROOT = "resources/maps";
// Each immediate subdirectory is a mod: data/<mod>/main.lua and
// data/<mod>/models/*.lua with optional matching .glb meshes
// (no_mesh.glb in base/models is the fallback).
constexpr const char* DATA_ROOT = "data";

std::vector<std::filesystem::path> collect_lua_files(
    const std::filesystem::path& root,
    const char* extension
)
{
    std::vector<std::filesystem::path> files;

    std::error_code error;

    std::filesystem::recursive_directory_iterator entry(
        root,
        std::filesystem::directory_options::skip_permission_denied,
        error
    );

    if (error) {
        return files;
    }

    const std::filesystem::recursive_directory_iterator end;

    while (entry != end) {
        std::error_code file_error;

        if (entry->is_regular_file(file_error)
            && entry->path().extension() == extension) {
            files.push_back(entry->path());
        }

        entry.increment(error);

        if (error) {
            break;
        }
    }

    std::sort(files.begin(), files.end());

    return files;
}

bool run_lua_file(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& path
)
{
    sol::protected_function_result result =
        lua.safe_script_file(path.generic_string(), sol::script_pass_on_error);

    if (!result.valid()) {
        const sol::error error = result;

        event_bus.publish(LogMessage{
            std::string("lua error in ")
                + path.generic_string()
                + ": "
                + error.what()
        });

        return false;
    }

    return true;
}

void load_lua_directory(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& root,
    const char* extension,
    const char* kind
)
{
    const std::vector<std::filesystem::path> files =
        collect_lua_files(root, extension);

    if (files.empty()) {
        event_bus.publish(LogMessage{
            std::string("no ") + kind + " found in " + root.generic_string()
        });

        return;
    }

    std::size_t loaded = 0;

    for (const std::filesystem::path& file : files) {
        if (run_lua_file(lua, event_bus, file)) {
            ++loaded;
        }
    }

    event_bus.publish(LogMessage{
        "loaded " + std::to_string(loaded)
            + "/" + std::to_string(files.size())
            + " " + kind + " from " + root.generic_string()
    });
}

void load_mod_scripts(
    sol::state& lua,
    EventBus& event_bus,
    const std::vector<std::filesystem::path>& mods,
    std::string& current_mod
)
{
    std::size_t loaded = 0;

    for (const std::filesystem::path& mod : mods) {
        const std::filesystem::path script = mod / "main.lua";

        std::error_code error;

        if (!std::filesystem::is_regular_file(script, error)) {
            continue;
        }

        current_mod = mod.filename().string();

        if (run_lua_file(lua, event_bus, script)) {
            ++loaded;
        }
    }

    current_mod.clear();

    event_bus.publish(LogMessage{
        "loaded " + std::to_string(loaded) + " mod script(s)"
    });
}

std::string qualified_name(
    const std::string& mod,
    const std::string& name
)
{
    if (mod.empty() || name.find(':') != std::string::npos) {
        return name;
    }

    return mod + ":" + name;
}

sol::table recipe_to_table(
    sol::state& lua,
    const std::map<std::string, double>& recipe
)
{
    sol::table result = lua.create_table();

    for (const auto& entry : recipe) {
        result[entry.first] = entry.second;
    }

    return result;
}

void register_game_api(
    sol::state& lua,
    EventBus& event_bus,
    GameState& game_state,
    EngineState& engine_state,
    BuildingDefinitions& definitions,
    std::string& current_mod
)
{
    sol::table game = lua.create_named_table("game");

    game.set_function(
        "createResource",
        [&game_state, &event_bus, &current_mod](
            const std::string& name,
            sol::optional<sol::object> second,
            sol::optional<lua_Integer> third
        ) {
            if (name.empty()) {
                event_bus.publish(LogMessage{
                    "createResource: name must not be empty"
                });

                return false;
            }

            if (!current_mod.empty()
                && name.find(':') != std::string::npos) {
                event_bus.publish(LogMessage{
                    "createResource: '" + name + "' is not relative to mod '"
                        + current_mod + "'"
                });

                return false;
            }

            bool is_flow = false;
            lua_Integer initial_amount = 0;

            if (second.has_value()) {
                sol::object value = *second;

                if (value.get_type() == sol::type::boolean) {
                    is_flow = value.as<bool>();

                    if (is_flow) {
                        if (third.has_value()) {
                            event_bus.publish(LogMessage{
                                "createResource: flow resource '" + name
                                    + "' cannot have an initial amount"
                            });
                            return false;
                        }
                    } else {
                        initial_amount = third.value_or(0);
                    }
                } else if (value.get_type() == sol::type::number) {
                    initial_amount = value.as<lua_Integer>();

                    if (third.has_value()) {
                        event_bus.publish(LogMessage{
                            "createResource: unexpected third argument"
                        });
                        return false;
                    }
                } else if (value.get_type() != sol::type::lua_nil) {
                    event_bus.publish(LogMessage{
                        "createResource: second argument must be a flow "
                        "boolean or amount"
                    });
                    return false;
                }
            }

            const std::string key = is_flow
                ? name
                : qualified_name(current_mod, name);

            if (!game_state.createResource(
                    key,
                    static_cast<std::int64_t>(initial_amount),
                    is_flow)) {
                event_bus.publish(LogMessage{
                    "resource already exists: " + key
                });

                return false;
            }

            if (is_flow) {
                event_bus.publish(LogMessage{
                    "created flow resource " + key
                });
            } else {
                event_bus.publish(LogMessage{
                    "created resource " + key + " = "
                        + std::to_string(initial_amount)
                });
            }

            return true;
        }
    );

    game.set_function(
        "getResource",
        [&game_state, &current_mod](const std::string& name) {
            std::string key = qualified_name(current_mod, name);

            if (!game_state.hasResource(key)
                && game_state.hasResource(name)) {
                key = name;
            }

            if (game_state.isFlowResource(key)) {
                return game_state.flowResourceAmount(key);
            }

            return static_cast<double>(game_state.resourceAmount(key));
        }
    );

    game.set_function(
        "placeBuilding",
        [&game_state, &engine_state, &definitions, &event_bus, &current_mod](
            const std::string& name,
            lua_Integer cell_x,
            lua_Integer cell_z
        ) {
            const std::string key = qualified_name(current_mod, name);
            const BuildingDefinition* definition = definitions.find(key);

            if (definition == nullptr) {
                event_bus.publish(LogMessage{
                    "placeBuilding: unknown building '" + key + "'"
                });
                return false;
            }

            return game_state.placeBuilding(
                key,
                definition->width_m,
                definition->depth_m,
                static_cast<std::int64_t>(cell_x),
                static_cast<std::int64_t>(cell_z),
                engine_state.terrain_cells,
                event_bus
            );
        }
    );

    game.set_function(
        "buildings",
        [&lua, &game_state, &definitions]() {
            sol::table result = lua.create_table();
            const std::vector<BuildingPlacement>& placements =
                game_state.buildingPlacements();

            for (std::size_t i = 0; i < placements.size(); ++i) {
                sol::table entry = lua.create_table();
                entry["id"] = placements[i].id;
                entry["name"] = placements[i].name;
                entry["cell_x"] = placements[i].cell_x;
                entry["cell_z"] = placements[i].cell_z;

                const BuildingDefinition* definition =
                    definitions.find(placements[i].name);
                const BuildingDefinition empty_definition;
                const BuildingDefinition& stats =
                    definition != nullptr ? *definition : empty_definition;

                entry["construction_cost"] = stats.construction_cost;
                entry["total_no_occupancy"] = stats.total_no_occupancy;
                entry["required_employees"] = stats.required_employees;
                entry["empty_upkeep"] = stats.empty_upkeep;
                entry["current_occupancy"] =
                    placements[i].current_occupancy;
                entry["current_employees"] =
                    placements[i].current_employees;
                entry["inputs"] = recipe_to_table(lua, stats.inputs);
                entry["outputs"] = recipe_to_table(lua, stats.outputs);
                entry["pollution"] = stats.pollution;
                entry["happiness"] = stats.happiness;
                entry["health"] = stats.health;
                entry["education"] = stats.education;
                entry["entertainment"] = stats.entertainment;
                entry["safety"] = stats.safety;
                entry["attractiveness"] = stats.attractiveness;
                entry["fire_risk"] = stats.fire_risk;
                entry["maintenance_level"] = stats.maintenance_level;

                result[i + 1] = entry;
            }

            return result;
        }
    );

    game.set_function(
        "powerGrid",
        [&lua, &game_state]() {
            const PowerGridSummary& summary = game_state.powerGrid();
            sol::table result = lua.create_table();
            result["production"] = summary.production;
            result["consumption"] = summary.consumption;
            result["satisfaction"] = summary.satisfaction;
            result["powered"] = summary.powered;
            return result;
        }
    );

    game.set_function(
        "createGroup",
        [&game_state, &event_bus](sol::optional<lua_Integer> home_building_id) {
            const lua_Integer value = home_building_id.value_or(0);

            if (value < 0) {
                event_bus.publish(LogMessage{
                    "createGroup: building id must not be negative"
                });
                return static_cast<lua_Integer>(kNoId);
            }

            const GroupId group_id = game_state.createGroup(
                static_cast<BuildingId>(value));

            if (group_id == kNoId) {
                event_bus.publish(LogMessage{
                    "createGroup: unknown building "
                        + std::to_string(value)
                });
                return static_cast<lua_Integer>(kNoId);
            }

            return static_cast<lua_Integer>(group_id);
        }
    );

    game.set_function(
        "spawnAgent",
        [&game_state, &engine_state, &event_bus](
            const std::string& kind_name,
            double cell_x,
            double cell_z,
            sol::optional<lua_Integer> group_id
        ) {
            AgentKind kind = AgentKind::Person;

            if (!agent_kind_from_name(kind_name, kind)) {
                event_bus.publish(LogMessage{
                    "spawnAgent: unknown agent kind '" + kind_name + "'"
                });

                return false;
            }

            if (group_id.has_value()) {
                if (*group_id <= 0) {
                    event_bus.publish(LogMessage{
                        "spawnAgent: unknown group "
                            + std::to_string(*group_id)
                    });
                    return false;
                }

                return game_state.spawnAgentInGroup(
                    kind,
                    cell_x,
                    cell_z,
                    engine_state.terrain_cells,
                    static_cast<GroupId>(*group_id),
                    event_bus
                );
            }

            return game_state.spawnAgent(
                kind, cell_x, cell_z, engine_state.terrain_cells, event_bus);
        }
    );

    game.set_function(
        "agents",
        [&lua, &game_state]() {
            sol::table result = lua.create_table();
            const std::vector<Agent>& list = game_state.agents();

            for (std::size_t i = 0; i < list.size(); ++i) {
                sol::table entry = lua.create_table();
                entry["kind"] = agent_kind_name(list[i].kind);
                entry["workplace_id"] = list[i].workplace_building_id;
                entry["cell_x"] = list[i].cell_x;
                entry["cell_z"] = list[i].cell_z;

                sol::table needs = lua.create_table();

                for (std::size_t n = 0; n < kAgentNeedCount; ++n) {
                    needs[agent_need_name(static_cast<AgentNeed>(n))] =
                        list[i].needs[n];
                }

                entry["needs"] = needs;

                sol::table attributes = lua.create_table();

                for (std::size_t n = 0; n < kAgentAttributeCount; ++n) {
                    attributes[
                        agent_attribute_name(static_cast<AgentAttribute>(n))
                    ] = list[i].attributes[n];
                }

                entry["attributes"] = attributes;

                result[i + 1] = entry;
            }

            return result;
        }
    );

    game.set_function(
        "setTerrainSize",
        [&game_state, &engine_state, &event_bus](lua_Integer cells) {
            if (cells <= 0) {
                event_bus.publish(LogMessage{
                    "setTerrainSize: terrain size must be greater than 0"
                });

                return false;
            }

            if (cells > static_cast<lua_Integer>(
                    std::numeric_limits<std::uint32_t>::max())) {
                event_bus.publish(LogMessage{
                    "setTerrainSize: terrain size is too large"
                });

                return false;
            }

            engine_state.terrain_cells = static_cast<std::uint32_t>(cells);
            game_state.initializeTerrainCells(engine_state.terrain_cells);

            event_bus.publish(LogMessage{
                "terrain size set to " + std::to_string(cells) + " cells"
            });

            return true;
        }
    );

    sol::table engine = lua.create_named_table("engine");

    engine.set_function(
        "visualizeDepthBuffer",
        [&engine_state, &event_bus](sol::optional<bool> enabled) {
            engine_state.visualize_depth =
                enabled.value_or(!engine_state.visualize_depth);

            event_bus.publish(LogMessage{
                engine_state.visualize_depth
                    ? "depth buffer visualization: on"
                    : "depth buffer visualization: off"
            });

            return engine_state.visualize_depth;
        }
    );

    engine.set_function(
        "visualizePollution",
        [&engine_state, &event_bus](sol::optional<bool> enabled) {
            engine_state.visualize_pollution =
                enabled.value_or(!engine_state.visualize_pollution);

            event_bus.publish(LogMessage{
                engine_state.visualize_pollution
                    ? "pollution visualization: on"
                    : "pollution visualization: off"
            });

            return engine_state.visualize_pollution;
        }
    );
}
}

bool init_game_lua(
    sol::state& lua,
    EventBus& event_bus,
    GameState& game_state,
    EngineState& engine_state,
    BuildingDefinitions& definitions,
    std::string& current_mod
)
{
    lua.open_libraries(
        sol::lib::base,
        sol::lib::math,
        sol::lib::string,
        sol::lib::table);

    lua_State* lua_state = lua.lua_state();

    lua.set_function("print", [&event_bus, lua_state](sol::variadic_args args) {
        std::string line;

        for (auto arg : args) {
            if (!line.empty()) {
                line += ' ';
            }

            std::size_t length = 0;
            const char* text = luaL_tolstring(lua_state, arg.stack_index(), &length);

            line.append(text, length);
            lua_pop(lua_state, 1);
        }

        event_bus.publish(LogMessage{ std::move(line) });
    });

    register_game_api(
        lua,
        event_bus,
        game_state,
        engine_state,
        definitions,
        current_mod);

    const std::optional<std::vector<std::filesystem::path>> mods =
        resolveModOrder(lua, event_bus, DATA_ROOT);

    if (!mods) {
        return false;
    }

    definitions.load(lua, event_bus, *mods);
    game_state.setBuildingDefinitions(definitions);

    load_mod_scripts(lua, event_bus, *mods, current_mod);

    load_lua_directory(lua, event_bus, MAPS_ROOT, ".map", "maps");

    return true;
}
