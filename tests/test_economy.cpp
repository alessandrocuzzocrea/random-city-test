#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/simulation.h"

static std::filesystem::path testHelperMakeEconomyDir(const std::string& name)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("random_city_test_" + name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path / "base" / "models");

    return path;
}

static void testHelperWriteEconomyFile(
    const std::filesystem::path& path,
    const std::string& text
)
{
    std::ofstream file(path, std::ios::binary);

    file << text;
}

static void testHelperAddEconomyBuilding(
    const std::filesystem::path& dir,
    const std::string& name,
    int construction_cost,
    int empty_upkeep
)
{
    const std::filesystem::path models = dir / "base" / "models";

    testHelperWriteEconomyFile(models / (name + ".glb"), "");
    testHelperWriteEconomyFile(
        models / (name + ".lua"),
        "return { display_name = \"" + name + "\", "
        "footprint = { width = 4, depth = 4 }, "
        "construction_cost = " + std::to_string(construction_cost) + ", "
        "empty_upkeep = " + std::to_string(empty_upkeep) + " }"
    );
}

static void testHelperAddEconomyRecipeBuilding(
    const std::filesystem::path& dir,
    const std::string& name,
    const std::string& stats
)
{
    const std::filesystem::path models = dir / "base" / "models";

    testHelperWriteEconomyFile(models / (name + ".glb"), "");
    testHelperWriteEconomyFile(
        models / (name + ".lua"),
        "return { display_name = \"" + name + "\", "
        "footprint = { width = 4, depth = 4 }, " + stats + " }"
    );
}

static void testHelperLoadEconomyDefinitions(
    const std::filesystem::path& dir,
    EventBus& event_bus,
    BuildingDefinitions& definitions
)
{
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    REQUIRE(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.find("base:house_1") != nullptr);
    REQUIRE(definitions.find("base:power_plan_1") != nullptr);
    REQUIRE(definitions.find("base:park") != nullptr);
}

static void testHelperCollectEconomyLogs(
    EventBus& event_bus,
    std::vector<std::string>& logs
)
{
    event_bus.subscribe([&logs](const Event& event) {
        const LogMessage* log_message = dynamic_cast<const LogMessage*>(&event);

        if (log_message != nullptr) {
            logs.push_back(log_message->message);
        }
    });
}

TEST_CASE("resources lists all created currencies with amounts", "[economy]")
{
    GameState game_state;

    CHECK(game_state.resources().empty());

    REQUIRE(game_state.createResource(kCurrencyResource, 150));
    REQUIRE(game_state.createResource("base:gold", 10));
    REQUIRE(game_state.createResource("base:diamond", 1));

    REQUIRE(game_state.resources().size() == 3);
    CHECK(game_state.resources().at(kCurrencyResource) == 150);
    CHECK(game_state.resources().at("base:gold") == 10);
    CHECK(game_state.resources().at("base:diamond") == 1);
}

TEST_CASE("building recipes consume inputs and produce outputs monthly", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_recipes");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);
    testHelperAddEconomyRecipeBuilding(
        dir,
        "smelter",
        "construction_cost = 0, empty_upkeep = 0, "
        "inputs = { uranium = 2 }, "
        "outputs = { gold = 5, electricity = 3 }"
    );

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 100));
    REQUIRE(game_state.createResource("base:uranium", 5));

    REQUIRE(game_state.placeBuilding(
        "base:smelter", 4, 4, 0, 0, 1024, event_bus));
    CHECK(game_state.buildingPlacements()[0].active);
    CHECK_FALSE(game_state.hasResource("base:gold"));

    const std::int64_t month = Simulation::MINUTES_PER_MONTH;

    game_state.updateEconomy(month);
    CHECK(game_state.resourceAmount("base:uranium") == 3);
    CHECK(game_state.resourceAmount("base:gold") == 5);
    CHECK_FALSE(game_state.hasResource("base:electricity"));
    CHECK_FALSE(game_state.hasResource("electricity"));
    CHECK(game_state.resources().size() == 3);
    CHECK(game_state.buildingPlacements()[0].active);

    game_state.updateEconomy(2 * month);
    CHECK(game_state.resourceAmount("base:uranium") == 1);
    CHECK(game_state.resourceAmount("base:gold") == 10);
    CHECK(game_state.buildingPlacements()[0].active);

    game_state.updateEconomy(3 * month);
    CHECK(game_state.resourceAmount("base:uranium") == 1);
    CHECK(game_state.resourceAmount("base:gold") == 10);
    CHECK_FALSE(game_state.buildingPlacements()[0].active);
}

TEST_CASE("construction charges currency and rejects shortfall", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_construction");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);

    EventBus event_bus;
    std::vector<std::string> logs;
    testHelperCollectEconomyLogs(event_bus, logs);

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 600));

    REQUIRE(game_state.placeBuilding(
        "base:house_1", 4, 4, 0, 0, 1024, event_bus));
    CHECK(game_state.resourceAmount(kCurrencyResource) == 500);
    REQUIRE_FALSE(logs.empty());
    CHECK(logs.back()
        == "placed base:house_1 at cell (0, 0), occupying 4 x 4 cells");

    REQUIRE(game_state.placeBuilding(
        "base:power_plan_1", 4, 4, 10, 0, 1024, event_bus));
    CHECK(game_state.resourceAmount(kCurrencyResource) == 0);
    REQUIRE_FALSE(logs.empty());
    CHECK(logs.back()
        == "placed base:power_plan_1 at cell (10, 0), occupying 4 x 4 cells");

    CHECK_FALSE(game_state.placeBuilding(
        "base:house_1", 4, 4, 20, 0, 1024, event_bus));
    CHECK(game_state.buildingPlacements().size() == 2);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 0);
    REQUIRE_FALSE(logs.empty());
    CHECK(logs.back()
        == "placeBuilding: not enough base:currency for base:house_1: "
           "need 100, have 0");
}

TEST_CASE("missing currency disables economy", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_no_currency");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    CHECK_FALSE(game_state.hasResource(kCurrencyResource));

    REQUIRE(game_state.placeBuilding(
        "base:house_1", 4, 4, 0, 0, 1024, event_bus));
    REQUIRE(game_state.placeBuilding(
        "base:power_plan_1", 4, 4, 10, 0, 1024, event_bus));
    CHECK(game_state.buildingPlacements().size() == 2);
    CHECK_FALSE(game_state.hasResource(kCurrencyResource));
}

TEST_CASE("monthly upkeep charges all buildings including occupied", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_upkeep");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 1000));

    REQUIRE(game_state.placeBuilding(
        "base:house_1", 4, 4, 0, 0, 1024, event_bus));
    REQUIRE(game_state.placeBuilding(
        "base:power_plan_1", 4, 4, 10, 0, 1024, event_bus));
    REQUIRE(game_state.resourceAmount(kCurrencyResource) == 400);

    const BuildingId house_id = game_state.buildingPlacements()[0].id;
    const GroupId family_id = game_state.createGroup(house_id);

    REQUIRE(game_state.spawnAgentInGroup(
        AgentKind::Person, 1.0, 1.0, 1024, family_id, event_bus));
    REQUIRE(game_state.buildingPlacements()[0].current_occupancy == 1);

    const std::int64_t month = Simulation::MINUTES_PER_MONTH;
    REQUIRE(month == 43200);

    game_state.updateEconomy(month - 1);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 400);

    game_state.updateEconomy(month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 378);

    game_state.updateEconomy(month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 378);

    game_state.updateEconomy(3 * month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 334);
}

TEST_CASE("upkeep may go negative and blocks further placement", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_negative");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);

    EventBus event_bus;
    std::vector<std::string> logs;
    testHelperCollectEconomyLogs(event_bus, logs);

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 10));

    REQUIRE(game_state.placeBuilding(
        "base:park", 4, 4, 0, 0, 1024, event_bus));
    CHECK(game_state.resourceAmount(kCurrencyResource) == 10);

    game_state.updateEconomy(Simulation::MINUTES_PER_MONTH);
    CHECK(game_state.resourceAmount(kCurrencyResource) == -10);

    CHECK_FALSE(game_state.placeBuilding(
        "base:house_1", 4, 4, 10, 0, 1024, event_bus));
    CHECK(game_state.buildingPlacements().size() == 1);
    CHECK(game_state.resourceAmount(kCurrencyResource) == -10);
    REQUIRE_FALSE(logs.empty());
    CHECK(logs.back()
        == "placeBuilding: not enough base:currency for base:house_1: "
           "need 100, have -10");
}

TEST_CASE("upkeep is not charged retroactively before currency exists", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_no_retroactive");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    REQUIRE(game_state.placeBuilding(
        "base:park", 4, 4, 0, 0, 1024, event_bus));

    const std::int64_t month = Simulation::MINUTES_PER_MONTH;

    game_state.updateEconomy(2 * month);
    REQUIRE(game_state.createResource(kCurrencyResource, 100));
    game_state.updateEconomy(2 * month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 100);

    game_state.updateEconomy(3 * month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 80);
}
