#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include "game_config.h"

static std::filesystem::path configTempDir(const std::string& name)
{
    const std::filesystem::path path =
        std::filesystem::temp_directory_path()
        / ("random_city_game_config_" + name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);

    return path;
}

static std::filesystem::path writeConfig(
    const std::filesystem::path& dir,
    const std::string& content
)
{
    const std::filesystem::path path = dir / "game.ini";
    std::ofstream file(path, std::ios::binary);
    file << content;
    return path;
}

static bool hasGameIniPrefix(const std::string& error)
{
    return error.rfind("game.ini:", 0) == 0;
}

static bool hasLineNumber(const std::string& error, int line_number)
{
    return error.find("line " + std::to_string(line_number) + ":")
        != std::string::npos;
}

static void checkInvalid(
    const std::string& name,
    const std::string& content,
    int expected_line
)
{
    const std::filesystem::path dir = configTempDir(name);
    const std::filesystem::path path = writeConfig(dir, content);

    GameConfig config;
    config.fov = 42.0f;
    config.agent_simulation = false;
    std::string error;

    const bool loaded = load_game_config(path, config, error);

    CHECK_FALSE(loaded);
    CHECK_FALSE(error.empty());
    CHECK(hasGameIniPrefix(error));
    CHECK(hasLineNumber(error, expected_line));
    CHECK(config.fov == 42.0f);
    CHECK_FALSE(config.agent_simulation);
}

TEST_CASE("load_game_config treats a missing file as unchanged defaults", "[game_config]")
{
    const std::filesystem::path dir = configTempDir("missing");

    GameConfig config;
    std::string error = "stale";

    const bool loaded = load_game_config(dir / "game.ini", config, error);

    CHECK(loaded);
    CHECK(error.empty());
    CHECK(config.fov == 60.0f);
    CHECK(config.agent_simulation);
    CHECK(config.show_fps_counter);
    CHECK(config.default_speed == 1);
}

TEST_CASE("load_game_config parses valid settings", "[game_config]")
{
    const std::filesystem::path dir = configTempDir("valid");
    const std::string content =
        "\xEF\xBB\xBF# comment\r\n"
        "  ; another comment\r\n"
        "\r\n"
        "  [ GrApHiCs ]  \r\n"
        "\t FoV = 75.5 \r\n"
        "Show_Fps_Counter = FALSE\r\n"
        "\r\n"
        "  [ SIMULATION ]\r\n"
        "Agent_Simulation = FALSE\r\n"
        "Default_Speed = 4\r\n"
        "  [graphics]  \r\n"
        "  [simulation]  \r\n";

    const std::filesystem::path path = writeConfig(dir, content);

    GameConfig config;
    std::string error = "stale";

    const bool loaded = load_game_config(path, config, error);

    REQUIRE(loaded);
    CHECK(error.empty());
    CHECK(config.fov == Catch::Approx(75.5f));
    CHECK_FALSE(config.agent_simulation);
    CHECK_FALSE(config.show_fps_counter);
    CHECK(config.default_speed == 4);
}

TEST_CASE("load_game_config rejects invalid content", "[game_config]")
{
    checkInvalid("key_before_section", "fov = 60\n", 1);
    checkInvalid("unknown_section", "[audio]\n", 1);
    checkInvalid("unknown_key", "[graphics]\nfoo = 1\n", 2);
    checkInvalid("unknown_key_in_simulation", "[simulation]\nfov = 60\n", 2);
    checkInvalid("malformed_line", "[graphics]\nnot a key value\n", 2);
    checkInvalid("duplicate_key", "[graphics]\nfov = 60\nfov = 70\n", 3);
    checkInvalid(
        "duplicate_key_repeated_section",
        "[graphics]\nfov = 60\n"
        "[simulation]\nagent_simulation = true\n"
        "[graphics]\nfov = 70\n",
        6
    );
    checkInvalid("missing_value", "[graphics]\nfov =\n", 2);
    checkInvalid("missing_key", "[graphics]\n= 60\n", 2);
    checkInvalid("extra_after_section", "[graphics] extra\n", 1);
    checkInvalid("fov_zero", "[graphics]\nfov = 0\n", 2);
    checkInvalid("fov_180", "[graphics]\nfov = 180\n", 2);
    checkInvalid("fov_negative", "[graphics]\nfov = -10\n", 2);
    checkInvalid("fov_non_numeric", "[graphics]\nfov = wide\n", 2);
    checkInvalid("fov_non_finite", "[graphics]\nfov = inf\n", 2);
    checkInvalid("fov_trailing_text", "[graphics]\nfov = 60deg\n", 2);
    checkInvalid("bool_numeric", "[simulation]\nagent_simulation = 1\n", 2);
    checkInvalid("bool_yes", "[simulation]\nagent_simulation = yes\n", 2);
    checkInvalid("bool_missing", "[simulation]\nagent_simulation =\n", 2);
    checkInvalid(
        "fps_bool_numeric",
        "[graphics]\nshow_fps_counter = 1\n",
        2
    );
    checkInvalid(
        "fps_duplicate",
        "[graphics]\nshow_fps_counter = true\nshow_fps_counter = false\n",
        3
    );
    checkInvalid(
        "speed_negative",
        "[simulation]\ndefault_speed = -1\n",
        2
    );
    checkInvalid(
        "speed_too_high",
        "[simulation]\ndefault_speed = 7\n",
        2
    );
    checkInvalid(
        "speed_non_numeric",
        "[simulation]\ndefault_speed = fast\n",
        2
    );
    checkInvalid(
        "speed_duplicate",
        "[simulation]\ndefault_speed = 1\ndefault_speed = 2\n",
        3
    );
}

TEST_CASE("load_game_config rejects an unreadable path", "[game_config]")
{
    const std::filesystem::path dir = configTempDir("unreadable");

    GameConfig config;
    config.fov = 42.0f;
    config.agent_simulation = false;
    std::string error;

    const bool loaded = load_game_config(dir, config, error);

    CHECK_FALSE(loaded);
    CHECK_FALSE(error.empty());
    CHECK(hasGameIniPrefix(error));
    CHECK(config.fov == 42.0f);
    CHECK_FALSE(config.agent_simulation);
}
