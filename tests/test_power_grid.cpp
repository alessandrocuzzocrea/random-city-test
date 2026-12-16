#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include "events/event_bus.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/power_grid.h"
#include "game/simulation.h"

static std::filesystem::path testHelperMakePowerDir(const std::string& name)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("random_city_test_" + name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path / "base" / "models");

    return path;
}

static void testHelperWritePowerFile(
    const std::filesystem::path& path,
    const std::string& text
)
{
    std::ofstream file(path, std::ios::binary);

    file << text;
}

static void testHelperAddBuilding(
    const std::filesystem::path& dir,
    const std::string& name,
    const std::string& stats
)
{
    const std::filesystem::path models = dir / "base" / "models";

    testHelperWritePowerFile(models / (name + ".glb"), "");
    testHelperWritePowerFile(
        models / (name + ".lua"),
        "return { display_name = \"" + name + "\", "
        "footprint = { width = 10, depth = 10 }, " + stats + " }"
    );
}

TEST_CASE("power grid sums production and consumption", "[power_grid]")
{
    const std::filesystem::path dir = testHelperMakePowerDir("power_grid_sum");

    testHelperAddBuilding(dir, "house_1", "inputs = { electricity = 10 }");
    testHelperAddBuilding(dir, "power_plan_1", "outputs = { electricity = 25 }");

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    REQUIRE(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.find("base:house_1") != nullptr);
    REQUIRE(definitions.find("base:power_plan_1") != nullptr);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    REQUIRE(game_state.placeBuilding(
        "base:house_1", 10, 10, 0, 0, 1024, event_bus));
    REQUIRE(game_state.placeBuilding(
        "base:power_plan_1", 10, 10, 20, 0, 1024, event_bus));

    const PowerGridSummary& grid = game_state.powerGrid();

    CHECK(grid.production == Catch::Approx(25.0));
    CHECK(grid.consumption == Catch::Approx(10.0));
    CHECK(grid.satisfaction == Catch::Approx(1.0));
    CHECK(grid.powered == true);

    CHECK(game_state.removeBuildingAt(20, 0));

    const PowerGridSummary& after_removal = game_state.powerGrid();

    CHECK(after_removal.production == Catch::Approx(0.0));
    CHECK(after_removal.consumption == Catch::Approx(10.0));
    CHECK(after_removal.satisfaction == Catch::Approx(0.0));
    CHECK(after_removal.powered == false);
}

TEST_CASE("power grid equality counts as powered", "[power_grid]")
{
    const std::filesystem::path dir = testHelperMakePowerDir("power_grid_equal");

    testHelperAddBuilding(dir, "house_1", "inputs = { electricity = 10 }");
    testHelperAddBuilding(dir, "power_plan_1", "outputs = { electricity = 10 }");

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    REQUIRE(definitions.load(lua, event_bus, dir));

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    REQUIRE(game_state.placeBuilding(
        "base:house_1", 10, 10, 0, 0, 1024, event_bus));
    REQUIRE(game_state.placeBuilding(
        "base:power_plan_1", 10, 10, 20, 0, 1024, event_bus));

    const PowerGridSummary& grid = game_state.powerGrid();

    CHECK(grid.production == Catch::Approx(10.0));
    CHECK(grid.consumption == Catch::Approx(10.0));
    CHECK(grid.satisfaction == Catch::Approx(1.0));
    CHECK(grid.powered == true);
}

TEST_CASE("power grid shortage lowers satisfaction", "[power_grid]")
{
    const std::filesystem::path dir =
        testHelperMakePowerDir("power_grid_shortage");

    testHelperAddBuilding(dir, "house_1", "inputs = { electricity = 10 }");
    testHelperAddBuilding(dir, "power_plan_1", "outputs = { electricity = 5 }");

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    REQUIRE(definitions.load(lua, event_bus, dir));

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    REQUIRE(game_state.placeBuilding(
        "base:house_1", 10, 10, 0, 0, 1024, event_bus));
    REQUIRE(game_state.placeBuilding(
        "base:power_plan_1", 10, 10, 20, 0, 1024, event_bus));

    const PowerGridSummary& grid = game_state.powerGrid();

    CHECK(grid.production == Catch::Approx(5.0));
    CHECK(grid.consumption == Catch::Approx(10.0));
    CHECK(grid.satisfaction == Catch::Approx(0.5));
    CHECK(grid.powered == false);
}

TEST_CASE("empty power grid is satisfied", "[power_grid]")
{
    const std::filesystem::path dir =
        testHelperMakePowerDir("power_grid_empty");

    testHelperAddBuilding(dir, "house_1", "inputs = { electricity = 10 }");

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    REQUIRE(definitions.load(lua, event_bus, dir));

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    const PowerGridSummary& grid = game_state.powerGrid();

    CHECK(grid.production == Catch::Approx(0.0));
    CHECK(grid.consumption == Catch::Approx(0.0));
    CHECK(grid.satisfaction == Catch::Approx(1.0));
    CHECK(grid.powered == true);
}

TEST_CASE("inactive buildings are excluded from power grid", "[power_grid]")
{
    const std::filesystem::path dir =
        testHelperMakePowerDir("power_grid_active");

    testHelperAddBuilding(
        dir,
        "reactor",
        "inputs = { uranium = 2 }, outputs = { electricity = 25 }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    REQUIRE(definitions.load(lua, event_bus, dir));

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 100));
    REQUIRE(game_state.placeBuilding(
        "base:reactor", 10, 10, 0, 0, 1024, event_bus));

    CHECK_FALSE(game_state.buildingPlacements()[0].active);
    CHECK(game_state.powerGrid().production == Catch::Approx(0.0));

    REQUIRE(game_state.createResource("base:uranium", 4));

    game_state.updateEconomy(Simulation::MINUTES_PER_MONTH);
    CHECK(game_state.resourceAmount("base:uranium") == 2);
    CHECK(game_state.buildingPlacements()[0].active);
    CHECK(game_state.powerGrid().production == Catch::Approx(25.0));

    game_state.updateEconomy(2 * Simulation::MINUTES_PER_MONTH);
    CHECK(game_state.resourceAmount("base:uranium") == 0);
    CHECK(game_state.buildingPlacements()[0].active);
    CHECK(game_state.powerGrid().production == Catch::Approx(25.0));

    game_state.updateEconomy(3 * Simulation::MINUTES_PER_MONTH);
    CHECK_FALSE(game_state.buildingPlacements()[0].active);
    CHECK(game_state.powerGrid().production == Catch::Approx(0.0));
}
