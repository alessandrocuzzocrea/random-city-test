#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"

static std::filesystem::path testHelperMakeTempDir(const std::string& name)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("random_city_test_" + name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path / "base" / "models");

    return path;
}

static std::filesystem::path testHelperModelsDir(
    const std::filesystem::path& data_root
)
{
    return data_root / "base" / "models";
}

static void testHelperWriteTextFile(
    const std::filesystem::path& path,
    const std::string& text
)
{
    std::ofstream file(path, std::ios::binary);

    file << text;
}

static void testHelperCollectLogs(EventBus& event_bus, std::vector<std::string>& logs)
{
    event_bus.subscribe([&logs](const Event& event) {
        const LogMessage* log_message = dynamic_cast<const LogMessage*>(&event);

        if (log_message != nullptr) {
            logs.push_back(log_message->message);
        }
    });
}

static bool testHelperContainsText(
    const std::vector<std::string>& lines,
    const std::string& text
)
{
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].find(text) != std::string::npos) {
            return true;
        }
    }

    return false;
}

TEST_CASE("loads footprint and display name", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("load");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "house_1.lua",
        "return { display_name = \"House 1\", "
        "footprint = { width = 10, depth = 6 } }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 1);

    const BuildingDefinition& definition = definitions.definitions()[0];

    CHECK(definition.name == "base:house_1");
    CHECK(definition.display_name == "House 1");
    CHECK(definition.width_m == 10);
    CHECK(definition.depth_m == 6);
    CHECK(definition.model_path
        == (testHelperModelsDir(dir) / "house_1.glb").generic_string());
    CHECK(definitions.find("base:house_1") != nullptr);
    CHECK(definitions.find("house_1") == nullptr);
    CHECK(definitions.find("House 1") == nullptr);
}

TEST_CASE("display name falls back to the file name", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("display_name_fallback");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_2.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "house_2.lua",
        "return { footprint = { width = 4, depth = 4 } }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 1);
    CHECK(definitions.definitions()[0].display_name == "house_2");
}

TEST_CASE("namespaces buildings by mod", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("mods");
    const std::filesystem::path mod_models = dir / "mods" / "models";

    std::filesystem::create_directories(mod_models);

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "house_1.lua",
        "return { footprint = { width = 10, depth = 10 } }"
    );

    testHelperWriteTextFile(mod_models / "house_1.glb", "");
    testHelperWriteTextFile(
        mod_models / "house_1.lua",
        "return { footprint = { width = 6, depth = 4 } }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 2);

    const BuildingDefinition* base_house = definitions.find("base:house_1");
    const BuildingDefinition* mod_house = definitions.find("mods:house_1");

    REQUIRE(base_house != nullptr);
    REQUIRE(mod_house != nullptr);
    CHECK(base_house->width_m == 10);
    CHECK(mod_house->width_m == 6);
    CHECK(base_house->model_path
        == (testHelperModelsDir(dir) / "house_1.glb").generic_string());
    CHECK(definitions.find("house_1") == nullptr);
}

TEST_CASE("uses default mesh when a building lua has no glb", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("default_mesh");
    const std::filesystem::path models = testHelperModelsDir(dir);
    const std::filesystem::path mod_models = dir / "mods" / "models";

    std::filesystem::create_directories(mod_models);

    testHelperWriteTextFile(models / "no_mesh.glb", "");
    testHelperWriteTextFile(
        models / "school.lua",
        "return { footprint = { width = 6, depth = 6 } }"
    );
    testHelperWriteTextFile(
        mod_models / "hospital.lua",
        "return { footprint = { width = 8, depth = 8 } }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 2);

    const BuildingDefinition* school = definitions.find("base:school");
    const BuildingDefinition* hospital = definitions.find("mods:hospital");

    REQUIRE(school != nullptr);
    REQUIRE(hospital != nullptr);
    CHECK(school->model_path
        == (models / "no_mesh.glb").generic_string());
    CHECK(hospital->model_path
        == (models / "no_mesh.glb").generic_string());
}

TEST_CASE("skips models without a companion lua file", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("no_lua");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "sphere.glb", "");

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    CHECK(definitions.definitions().empty());
}

TEST_CASE("ignores unknown keys", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("unknown_keys");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_3.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "house_3.lua",
        "return { color = \"red\", footprint = { width = 3, depth = 3 } }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 1);
    CHECK(definitions.definitions()[0].width_m == 3);
}

TEST_CASE("rejects invalid footprints", "[building_definitions]")
{
    SECTION("width is zero")
    {
        const std::filesystem::path dir = testHelperMakeTempDir("invalid_zero");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 0, depth = 10 } }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: footprint.width must be a positive integer"
        ));
    }

    SECTION("width is fractional")
    {
        const std::filesystem::path dir = testHelperMakeTempDir("invalid_fractional");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 7.5, depth = 10 } }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: footprint.width must be a positive integer"
        ));
    }

    SECTION("depth is missing")
    {
        const std::filesystem::path dir = testHelperMakeTempDir("invalid_depth_missing");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10 } }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: footprint.depth must be a positive integer"
        ));
    }
}

TEST_CASE("loads building floors", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("floors");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "tower.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "tower.lua",
        "return { footprint = { width = 4, depth = 4 }, floors = { "
        "{ level = 1, type = \"Empty\", "
        "allowed_types = { \"Empty\", \"Office\", \"Shop\" } }, "
        "{ level = 2, type = \"Restaurant\" } } }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 1);

    const BuildingDefinition& definition = definitions.definitions()[0];

    REQUIRE(definition.floors.size() == 2);
    CHECK(definition.floors[0].level == 1);
    CHECK(definition.floors[0].type == "Empty");
    REQUIRE(definition.floors[0].allowed_types.size() == 3);
    CHECK(definition.floors[0].allowed_types[0] == "Empty");
    CHECK(definition.floors[0].allowed_types[1] == "Office");
    CHECK(definition.floors[0].allowed_types[2] == "Shop");
    CHECK(definition.floors[1].level == 2);
    CHECK(definition.floors[1].type == "Restaurant");
    CHECK(definition.floors[1].allowed_types.empty());
}

TEST_CASE("flow resources are reserved names", "[building_definitions]")
{
    CHECK(is_flow_resource("electricity"));
    CHECK(is_flow_resource("water"));
    CHECK(is_flow_resource("sewage"));
    CHECK(is_flow_resource("garbage"));
    CHECK_FALSE(is_flow_resource("uranium"));
    CHECK_FALSE(is_flow_resource("base:uranium"));
    CHECK_FALSE(is_flow_resource("base:electricity"));
}

TEST_CASE("loads building stats", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("stats");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "house_1.lua",
        "return { display_name = \"House 1\", "
        "footprint = { width = 10, depth = 10 }, "
        "construction_cost = 100, total_no_occupancy = 6, "
        "required_employees = 3, empty_upkeep = 2, "
        "inputs = { electricity = 4.5, water = 3, uranium = 2, "
        "[\"other:ore\"] = 1 }, "
        "outputs = { electricity = 12.5, sewage = 2.5, garbage = 1.2, "
        "gold = 4 }, "
        "noise_pollution = 0.5, "
        "air_pollution = 0.3, happiness = 5, health = 1, education = 0, "
        "entertainment = 1, safety = 2, attractiveness = 3, fire_risk = 1, "
        "maintenance_level = 1.5 }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 1);

    const BuildingDefinition& definition = definitions.definitions()[0];

    CHECK(definition.construction_cost == 100);
    CHECK(definition.total_no_occupancy == 6);
    CHECK(definition.required_employees == 3);
    CHECK(definition.empty_upkeep == 2);
    REQUIRE(definition.inputs.size() == 4);
    CHECK(definition.inputs.at("electricity") == Catch::Approx(4.5));
    CHECK(definition.inputs.at("water") == Catch::Approx(3.0));
    CHECK(definition.inputs.at("base:uranium") == Catch::Approx(2.0));
    CHECK(definition.inputs.at("other:ore") == Catch::Approx(1.0));
    REQUIRE(definition.outputs.size() == 4);
    CHECK(definition.outputs.at("electricity") == Catch::Approx(12.5));
    CHECK(definition.outputs.at("sewage") == Catch::Approx(2.5));
    CHECK(definition.outputs.at("garbage") == Catch::Approx(1.2));
    CHECK(definition.outputs.at("base:gold") == Catch::Approx(4.0));
    CHECK(definition.noise_pollution == Catch::Approx(0.5));
    CHECK(definition.air_pollution == Catch::Approx(0.3));
    CHECK(definition.happiness == Catch::Approx(5.0));
    CHECK(definition.health == Catch::Approx(1.0));
    CHECK(definition.education == Catch::Approx(0.0));
    CHECK(definition.entertainment == Catch::Approx(1.0));
    CHECK(definition.safety == Catch::Approx(2.0));
    CHECK(definition.attractiveness == Catch::Approx(3.0));
    CHECK(definition.fire_risk == Catch::Approx(1.0));
    CHECK(definition.maintenance_level == Catch::Approx(1.5));
}

TEST_CASE("omitted building stats default to zero", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("stats_missing");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "house_1.lua",
        "return { footprint = { width = 10, depth = 10 } }"
    );

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    REQUIRE(definitions.definitions().size() == 1);

    const BuildingDefinition& definition = definitions.definitions()[0];

    CHECK(definition.construction_cost == 0);
    CHECK(definition.total_no_occupancy == 0);
    CHECK(definition.required_employees == 0);
    CHECK(definition.empty_upkeep == 0);
    CHECK(definition.inputs.empty());
    CHECK(definition.outputs.empty());
    CHECK(definition.noise_pollution == 0.0);
    CHECK(definition.air_pollution == 0.0);
    CHECK(definition.happiness == 0.0);
    CHECK(definition.health == 0.0);
    CHECK(definition.education == 0.0);
    CHECK(definition.entertainment == 0.0);
    CHECK(definition.safety == 0.0);
    CHECK(definition.attractiveness == 0.0);
    CHECK(definition.fire_risk == 0.0);
    CHECK(definition.maintenance_level == 0.0);
}

TEST_CASE("rejects invalid building stats", "[building_definitions]")
{
    SECTION("negative flow input")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_negative_flow");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "inputs = { electricity = -1 } }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: inputs.electricity must be a non-negative number"
        ));
    }

    SECTION("fractional stock input")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_fractional_stock");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "inputs = { uranium = 1.5 } }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: inputs.uranium must be a non-negative integer"
        ));
    }

    SECTION("negative stock output")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_negative_stock");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "outputs = { gold = -1 } }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: outputs.gold must be a non-negative integer"
        ));
    }

    SECTION("inputs is not a table")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_inputs_not_table");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "inputs = 5 }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: inputs must be a table"
        ));
    }

    SECTION("fractional integer stat")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_fractional");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "construction_cost = 1.5 }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: construction_cost must be a non-negative integer"
        ));
    }

    SECTION("string integer stat")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_string");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "total_no_occupancy = \"6\" }"
        );

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        BuildingDefinitions definitions;

        CHECK(definitions.load(lua, event_bus, dir));
        CHECK(definitions.definitions().empty());
        CHECK(testHelperContainsText(
            logs,
            "building base:house_1: total_no_occupancy must be a non-negative integer"
        ));
    }
}

TEST_CASE("rejects a lua file that does not return a table", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("not_a_table");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.lua", "return 42");

    EventBus event_bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(event_bus, logs);

    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;

    CHECK(definitions.load(lua, event_bus, dir));
    CHECK(definitions.definitions().empty());
    CHECK(testHelperContainsText(logs, "must return a table"));
}
