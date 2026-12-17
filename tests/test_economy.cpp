#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/navigation.h"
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

TEST_CASE("flow resources derive their value from buildings", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_flow_balance");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);
    testHelperAddEconomyRecipeBuilding(
        dir,
        "producer",
        "construction_cost = 0, empty_upkeep = 0, "
        "outputs = { electricity = 10, water = 20 }"
    );
    testHelperAddEconomyRecipeBuilding(
        dir,
        "consumer",
        "construction_cost = 0, empty_upkeep = 0, "
        "inputs = { electricity = 2.5, water = 3 }"
    );

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);
    REQUIRE(definitions.find("base:producer") != nullptr);
    REQUIRE(definitions.find("base:consumer") != nullptr);

    GameState state;
    state.setBuildingDefinitions(definitions);

    REQUIRE(state.createResource("electricity", 999, true));
    REQUIRE(state.createResource("water", 0, true));
    CHECK(state.hasResource("electricity"));
    CHECK(state.isFlowResource("electricity"));
    CHECK(state.flowResourceAmount("electricity") == Catch::Approx(0.0));
    CHECK(state.resourceAmount("electricity") == 0);

    REQUIRE(state.placeBuilding(
        "base:producer", 4, 4, 0, 0, 1024, event_bus));
    REQUIRE(state.placeBuilding(
        "base:consumer", 4, 4, 10, 0, 1024, event_bus));

    CHECK(state.flowResourceAmount("electricity") == Catch::Approx(7.5));
    CHECK(state.flowResourceAmount("water") == Catch::Approx(17.0));

    const FlowResourceSummary electricity =
        state.flowResourceSummary("electricity");
    CHECK(electricity.production == Catch::Approx(10.0));
    CHECK(electricity.consumption == Catch::Approx(2.5));
    CHECK(electricity.balance == Catch::Approx(7.5));
    CHECK(electricity.used_percent == Catch::Approx(25.0));

    const FlowResourceSummary water = state.flowResourceSummary("water");
    CHECK(water.production == Catch::Approx(20.0));
    CHECK(water.consumption == Catch::Approx(3.0));
    CHECK(water.balance == Catch::Approx(17.0));
    CHECK(water.used_percent == Catch::Approx(15.0));
    CHECK(state.resourceAmount("electricity") == 8);
    CHECK(state.resourceAmount("water") == 17);
    CHECK(state.resources().at("electricity") == 8);

    CHECK(state.removeBuildingAt(0, 0));
    CHECK(state.flowResourceAmount("electricity") == Catch::Approx(-2.5));
    CHECK(state.flowResourceAmount("water") == Catch::Approx(-3.0));
    CHECK(state.resourceAmount("electricity") == -3);

    const FlowResourceSummary no_production =
        state.flowResourceSummary("electricity");
    CHECK(no_production.production == Catch::Approx(0.0));
    CHECK(no_production.consumption == Catch::Approx(2.5));
    CHECK(no_production.used_percent == Catch::Approx(100.0));

    REQUIRE(state.createResource("base:uranium", 10));
    CHECK_FALSE(state.isFlowResource("base:uranium"));

    CHECK_FALSE(state.createResource("electricity", 5, true));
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
    CHECK(game_state.lastMonthRevenue() == -22);
    CHECK(game_state.lastMonthRevenueSources().empty());
    REQUIRE(game_state.lastMonthLossSources().size() == 2);
    CHECK(game_state.lastMonthLossSources()[0].name == "power_plan_1");
    CHECK(game_state.lastMonthLossSources()[0].amount == 20);
    CHECK(game_state.lastMonthLossSources()[1].name == "house_1");
    CHECK(game_state.lastMonthLossSources()[1].amount == 2);

    game_state.updateEconomy(month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 378);
    CHECK(game_state.lastMonthRevenue() == -22);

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

TEST_CASE("workplaces need one employee and agents walk to work", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_employees");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);
    testHelperAddEconomyRecipeBuilding(
        dir,
        "mine",
        "required_employees = 1, construction_cost = 0, empty_upkeep = 0, "
        "outputs = { gold = 5 }"
    );

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);
    REQUIRE(definitions.find("base:mine") != nullptr);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 1000));

    REQUIRE(game_state.placeBuilding(
        "base:mine", 4, 4, 0, 0, 1024, event_bus));
    const BuildingId mine_id = game_state.buildingPlacements()[0].id;

    CHECK(game_state.buildingPlacements()[0].current_employees == 0);
    CHECK_FALSE(game_state.buildingPlacements()[0].active);

    const std::int64_t month = Simulation::MINUTES_PER_MONTH;
    game_state.updateEconomy(month);
    CHECK_FALSE(game_state.hasResource("base:gold"));

    REQUIRE(game_state.spawnAgent(
        AgentKind::Person, 20.0, 20.0, 1024, event_bus));

    REQUIRE(game_state.agents().size() == 1);
    CHECK(game_state.agents()[0].workplace_building_id == mine_id);
    CHECK(game_state.agents()[0].state == AgentState::Work);
    CHECK(game_state.buildingPlacements()[0].current_employees == 1);
    CHECK(game_state.buildingPlacements()[0].active);

    REQUIRE(game_state.spawnAgent(
        AgentKind::Person, 22.0, 20.0, 1024, event_bus));
    CHECK(game_state.agents()[1].workplace_building_id == kNoId);
    CHECK(game_state.buildingPlacements()[0].current_employees == 1);

    game_state.updateEconomy(2 * month);
    CHECK(game_state.resourceAmount("base:gold") == 5);

    bool arrived = false;

    for (int step = 0; step < 2000 && !arrived; ++step) {
        game_state.updateAgents(1.0, 1024);

        const Agent& agent = game_state.agents()[0];
        const int cell_x = static_cast<int>(std::floor(agent.cell_x));
        const int cell_z = static_cast<int>(std::floor(agent.cell_z));

        CHECK_FALSE(cell_in_building_footprint(
            game_state.buildingPlacements(), cell_x, cell_z));

        if (agent.state == AgentState::Work && agent.path.empty()) {
            arrived = true;
        }
    }

    CHECK(arrived);

    CHECK(game_state.removeBuildingAt(0, 0));
    CHECK(game_state.agents()[0].workplace_building_id == kNoId);
    CHECK(game_state.agents()[0].state == AgentState::Idle);
}

TEST_CASE("occupied residential buildings pay monthly tax", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_tax");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);
    testHelperAddEconomyRecipeBuilding(
        dir,
        "condo",
        "total_no_occupancy = 4, construction_cost = 0, empty_upkeep = 0"
    );

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);
    REQUIRE(definitions.find("base:condo") != nullptr);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 1000));

    REQUIRE(game_state.placeBuilding(
        "base:condo", 4, 4, 0, 0, 1024, event_bus));

    const std::int64_t month = Simulation::MINUTES_PER_MONTH;

    // Empty residential building pays no tax.
    game_state.updateEconomy(month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 1000);
    CHECK(game_state.lastMonthRevenue() == 0);
    CHECK(game_state.lastMonthRevenueSources().empty());
    CHECK(game_state.lastMonthLossSources().empty());

    const BuildingId condo_id = game_state.buildingPlacements()[0].id;
    const GroupId group_id = game_state.createGroup(condo_id);
    REQUIRE(group_id != kNoId);
    REQUIRE(game_state.spawnAgentInGroup(
        AgentKind::Person, 1.0, 1.0, 1024, group_id, event_bus));
    REQUIRE(game_state.spawnAgentInGroup(
        AgentKind::Person, 2.0, 1.0, 1024, group_id, event_bus));
    REQUIRE(game_state.buildingPlacements()[0].current_occupancy == 2);

    // Two residents each pay 2 currency per month.
    game_state.updateEconomy(2 * month);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 1004);
    CHECK(game_state.lastMonthRevenue() == 4);
    REQUIRE(game_state.lastMonthRevenueSources().size() == 1);
    CHECK(game_state.lastMonthRevenueSources()[0].name == "condo");
    CHECK(game_state.lastMonthRevenueSources()[0].amount == 4);
    CHECK(game_state.lastMonthLossSources().empty());
}

TEST_CASE("monthly breakdown keeps only the top five sources", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_top_sources");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);

    for (int i = 1; i <= 6; ++i) {
        testHelperAddEconomyRecipeBuilding(
            dir,
            "cost_" + std::to_string(i),
            "construction_cost = 0, empty_upkeep = " + std::to_string(i)
        );
    }

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 1000));

    for (int i = 1; i <= 6; ++i) {
        const std::string name = "base:cost_" + std::to_string(i);
        REQUIRE(game_state.placeBuilding(
            name, 4, 4, (i - 1) * 4, 0, 1024, event_bus));
    }

    game_state.updateEconomy(Simulation::MINUTES_PER_MONTH);

    CHECK(game_state.lastMonthRevenue() == -21);
    REQUIRE(game_state.lastMonthLossSources().size() == 5);

    for (int i = 0; i < 5; ++i) {
        const int expected = 6 - i;
        CHECK(game_state.lastMonthLossSources()[i].name
            == "cost_" + std::to_string(expected));
        CHECK(game_state.lastMonthLossSources()[i].amount == expected);
    }
}

TEST_CASE("missing required input stops income but not upkeep", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_missing_input");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);
    testHelperAddEconomyRecipeBuilding(
        dir,
        "factory_home",
        "total_no_occupancy = 1, construction_cost = 0, empty_upkeep = 5, "
        "inputs = { coal = 2 }, outputs = { gold = 7 }"
    );

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);
    REQUIRE(definitions.find("base:factory_home") != nullptr);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);
    REQUIRE(game_state.createResource(kCurrencyResource, 100));
    REQUIRE(game_state.createResource("base:coal", 2));

    REQUIRE(game_state.placeBuilding(
        "base:factory_home", 4, 4, 0, 0, 1024, event_bus));
    const BuildingId building_id = game_state.buildingPlacements()[0].id;
    const GroupId group_id = game_state.createGroup(building_id);
    REQUIRE(group_id != kNoId);
    REQUIRE(game_state.spawnAgentInGroup(
        AgentKind::Person, 20.0, 20.0, 1024, group_id, event_bus));
    CHECK(game_state.buildingPlacements()[0].active);

    const std::int64_t month = Simulation::MINUTES_PER_MONTH;

    game_state.updateEconomy(month);
    CHECK(game_state.resourceAmount("base:coal") == 0);
    CHECK(game_state.resourceAmount("base:gold") == 7);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 97);
    CHECK(game_state.lastMonthRevenue() == -3);

    // Coal is gone: the building stops, earns no tax and produces nothing,
    // but upkeep is still charged.
    game_state.updateEconomy(2 * month);
    CHECK_FALSE(game_state.buildingPlacements()[0].active);
    CHECK(game_state.resourceAmount("base:gold") == 7);
    CHECK(game_state.resourceAmount(kCurrencyResource) == 92);
    CHECK(game_state.lastMonthRevenue() == -5);
    CHECK(game_state.lastMonthRevenueSources().empty());
    REQUIRE(game_state.lastMonthLossSources().size() == 1);
    CHECK(game_state.lastMonthLossSources()[0].name == "factory_home");
    CHECK(game_state.lastMonthLossSources()[0].amount == 5);
}

TEST_CASE("debug add people fills housing and jobs", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_add_people");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);
    testHelperAddEconomyRecipeBuilding(
        dir,
        "home",
        "total_no_occupancy = 4, construction_cost = 0, empty_upkeep = 0"
    );
    testHelperAddEconomyRecipeBuilding(
        dir,
        "mine",
        "required_employees = 1, construction_cost = 0, empty_upkeep = 0"
    );

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);
    REQUIRE(definitions.find("base:home") != nullptr);
    REQUIRE(definitions.find("base:mine") != nullptr);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    REQUIRE(game_state.placeBuilding(
        "base:home", 4, 4, 0, 0, 1024, event_bus));
    REQUIRE(game_state.placeBuilding(
        "base:mine", 4, 4, 10, 0, 1024, event_bus));

    const BuildingId home_id = game_state.buildingPlacements()[0].id;
    const BuildingId mine_id = game_state.buildingPlacements()[1].id;

    CHECK(game_state.agents().empty());

    game_state.addPeopleForHousingAndJobs(1024, event_bus);

    REQUIRE(game_state.agents().size() == 4);
    CHECK(game_state.buildingPlacements()[0].current_occupancy == 4);
    CHECK(game_state.buildingPlacements()[1].current_employees == 1);

    std::size_t housed = 0;
    std::size_t employed = 0;

    for (const Agent& agent : game_state.agents()) {
        if (agent.workplace_building_id == mine_id) {
            ++employed;
        }

        for (const Group& group : game_state.groups()) {
            if (group.id == agent.group_id && group.home_building_id == home_id) {
                ++housed;
                break;
            }
        }
    }

    CHECK(housed == 4);
    CHECK(employed == 1);
}

TEST_CASE("debug add people reuses existing homeless people", "[economy]")
{
    const std::filesystem::path dir =
        testHelperMakeEconomyDir("economy_add_people_reuse");

    testHelperAddEconomyBuilding(dir, "house_1", 100, 2);
    testHelperAddEconomyBuilding(dir, "power_plan_1", 500, 20);
    testHelperAddEconomyBuilding(dir, "park", 0, 20);
    testHelperAddEconomyRecipeBuilding(
        dir,
        "home",
        "total_no_occupancy = 4, construction_cost = 0, empty_upkeep = 0"
    );
    testHelperAddEconomyRecipeBuilding(
        dir,
        "mine",
        "required_employees = 1, construction_cost = 0, empty_upkeep = 0"
    );

    EventBus event_bus;

    BuildingDefinitions definitions;

    testHelperLoadEconomyDefinitions(dir, event_bus, definitions);

    GameState game_state;
    game_state.setBuildingDefinitions(definitions);

    REQUIRE(game_state.placeBuilding(
        "base:home", 4, 4, 0, 0, 1024, event_bus));
    REQUIRE(game_state.placeBuilding(
        "base:mine", 4, 4, 10, 0, 1024, event_bus));
    REQUIRE(game_state.spawnAgent(
        AgentKind::Person, 20.0, 20.0, 1024, event_bus));

    const BuildingId home_id = game_state.buildingPlacements()[0].id;
    const BuildingId mine_id = game_state.buildingPlacements()[1].id;

    game_state.addPeopleForHousingAndJobs(1024, event_bus);

    REQUIRE(game_state.agents().size() == 4);
    CHECK(game_state.buildingPlacements()[0].current_occupancy == 4);
    CHECK(game_state.buildingPlacements()[1].current_employees == 1);

    std::size_t housed = 0;
    std::size_t employed = 0;

    for (const Agent& agent : game_state.agents()) {
        if (agent.workplace_building_id == mine_id) {
            ++employed;
        }

        for (const Group& group : game_state.groups()) {
            if (group.id == agent.group_id && group.home_building_id == home_id) {
                ++housed;
                break;
            }
        }
    }

    CHECK(housed == 4);
    CHECK(employed == 1);
}
