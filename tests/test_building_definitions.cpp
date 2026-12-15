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

TEST_CASE("loads building stats", "[building_definitions]")
{
    const std::filesystem::path dir = testHelperMakeTempDir("stats");

    testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
    testHelperWriteTextFile(
        testHelperModelsDir(dir) / "house_1.lua",
        "return { display_name = \"House 1\", "
        "footprint = { width = 10, depth = 10 }, "
        "construction_cost = 100, total_no_occupancy = 6, empty_upkeep = 2, "
        "electricity_production = 12.5, electricity_consumption = 4.5, water_consumption = 3, "
        "sewage_production = 2.5, garbage_production = 1.2, "
        "heating_consumption = 2, noise_pollution = 0.5, "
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
    CHECK(definition.empty_upkeep == 2);
    CHECK(definition.electricity_production == Catch::Approx(12.5));
    CHECK(definition.electricity_consumption == Catch::Approx(4.5));
    CHECK(definition.water_consumption == Catch::Approx(3.0));
    CHECK(definition.sewage_production == Catch::Approx(2.5));
    CHECK(definition.garbage_production == Catch::Approx(1.2));
    CHECK(definition.heating_consumption == Catch::Approx(2.0));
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
    CHECK(definition.empty_upkeep == 0);
    CHECK(definition.electricity_production == 0.0);
    CHECK(definition.electricity_consumption == 0.0);
    CHECK(definition.water_consumption == 0.0);
    CHECK(definition.sewage_production == 0.0);
    CHECK(definition.garbage_production == 0.0);
    CHECK(definition.heating_consumption == 0.0);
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
    SECTION("negative continuous stat")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_negative");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "electricity_consumption = -1 }"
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
            "building base:house_1: electricity_consumption must be a non-negative number"
        ));
    }

    SECTION("negative electricity production")
    {
        const std::filesystem::path dir =
            testHelperMakeTempDir("stats_negative_production");

        testHelperWriteTextFile(testHelperModelsDir(dir) / "house_1.glb", "");
        testHelperWriteTextFile(
            testHelperModelsDir(dir) / "house_1.lua",
            "return { footprint = { width = 10, depth = 10 }, "
            "electricity_production = -1 }"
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
            "building base:house_1: electricity_production must be a non-negative number"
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
