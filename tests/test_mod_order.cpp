#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"

static std::filesystem::path testHelperModTempDir(const std::string& name)
{
    const std::filesystem::path path =
        std::filesystem::temp_directory_path()
        / ("random_city_mod_order_" + name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);

    return path;
}

static void testHelperWriteTextFile(
    const std::filesystem::path& path,
    const std::string& text
)
{
    std::ofstream file(path, std::ios::binary);

    file << text;
}

static void testHelperWriteMod(
    const std::filesystem::path& data_root,
    const std::string& name,
    const std::string& main_text,
    const std::string& require_text
)
{
    const std::filesystem::path mod_dir = data_root / name;

    std::filesystem::create_directories(mod_dir);

    if (!main_text.empty()) {
        testHelperWriteTextFile(mod_dir / "main.lua", main_text);
    }

    if (!require_text.empty()) {
        testHelperWriteTextFile(mod_dir / "require.lua", require_text);
    }
}

static std::vector<std::string> testHelperModNames(
    const std::vector<std::filesystem::path>& mods
)
{
    std::vector<std::string> names;

    for (const std::filesystem::path& mod : mods) {
        names.push_back(mod.filename().string());
    }

    return names;
}

static void testHelperCollectLogs(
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

TEST_CASE("loads base first then dependencies", "[mod_order]")
{
    const std::filesystem::path dir =
        testHelperModTempDir("dependencies");

    testHelperWriteMod(dir, "base", "", "");
    testHelperWriteMod(dir, "alpha", "", "");
    testHelperWriteMod(dir, "beta", "", "return { 'alpha', 'gamma' }");
    testHelperWriteMod(dir, "gamma", "", "");

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    const std::optional<std::vector<std::filesystem::path>> order =
        resolveModOrder(lua, event_bus, dir);

    REQUIRE(order.has_value());
    CHECK(testHelperModNames(*order) == std::vector<std::string>{
        "base", "alpha", "gamma", "beta" });
}

TEST_CASE("rejects a mod with a missing dependency", "[mod_order]")
{
    const std::filesystem::path dir =
        testHelperModTempDir("missing");

    testHelperWriteMod(dir, "base", "", "");
    testHelperWriteMod(dir, "needs_ghost", "", "return { 'ghost' }");
    testHelperWriteMod(dir, "dependent", "", "return { 'needs_ghost' }");
    testHelperWriteMod(dir, "free", "", "");

    EventBus event_bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(event_bus, logs);

    sol::state lua;
    lua.open_libraries(sol::lib::base);

    const std::optional<std::vector<std::filesystem::path>> order =
        resolveModOrder(lua, event_bus, dir);

    REQUIRE(order.has_value());
    CHECK(testHelperModNames(*order) == std::vector<std::string>{
        "base", "free" });
    CHECK(testHelperContainsText(logs, "requires unknown mod 'ghost'"));
    CHECK(testHelperContainsText(
        logs,
        "requires mod 'needs_ghost' which failed to load"));
}

TEST_CASE("rejects dependency cycles", "[mod_order]")
{
    const std::filesystem::path dir = testHelperModTempDir("cycle");

    testHelperWriteMod(dir, "base", "", "");
    testHelperWriteMod(dir, "x", "", "return { 'y' }");
    testHelperWriteMod(dir, "y", "", "return { 'x' }");
    testHelperWriteMod(dir, "z", "", "");

    EventBus event_bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(event_bus, logs);

    sol::state lua;
    lua.open_libraries(sol::lib::base);

    const std::optional<std::vector<std::filesystem::path>> order =
        resolveModOrder(lua, event_bus, dir);

    CHECK_FALSE(order.has_value());
    CHECK(testHelperContainsText(
        logs,
        "circular dependency between mods: x, y"));
}

TEST_CASE("rejects invalid require files", "[mod_order]")
{
    SECTION("require file does not return a table")
    {
        const std::filesystem::path dir =
            testHelperModTempDir("not_a_table");

        testHelperWriteMod(dir, "base", "", "");
        testHelperWriteMod(dir, "broken", "", "return 42");

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        const std::optional<std::vector<std::filesystem::path>> order =
            resolveModOrder(lua, event_bus, dir);

        REQUIRE(order.has_value());
        CHECK(testHelperModNames(*order) == std::vector<std::string>{
            "base" });
        CHECK(testHelperContainsText(
            logs,
            "must return an array of mod names"));
    }

    SECTION("require file has a lua error")
    {
        const std::filesystem::path dir =
            testHelperModTempDir("lua_error");

        testHelperWriteMod(dir, "base", "", "");
        testHelperWriteMod(dir, "broken", "", "return {");

        EventBus event_bus;
        std::vector<std::string> logs;
        testHelperCollectLogs(event_bus, logs);

        sol::state lua;
        lua.open_libraries(sol::lib::base);

        const std::optional<std::vector<std::filesystem::path>> order =
            resolveModOrder(lua, event_bus, dir);

        REQUIRE(order.has_value());
        CHECK(testHelperModNames(*order) == std::vector<std::string>{
            "base" });
        CHECK(testHelperContainsText(logs, "mod broken: lua error in"));
    }
}
