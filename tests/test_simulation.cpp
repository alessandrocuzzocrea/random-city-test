#include <catch2/catch_test_macros.hpp>

#include "game/simulation.h"

TEST_CASE("simulation starts at year 1 month 1 day 1 00:00", "[simulation]")
{
    Simulation simulation;

    REQUIRE_FALSE(simulation.paused());
    CHECK(simulation.speed_index() == 1);
    CHECK(simulation.game_seconds_per_real_second() == 3600.0);
    CHECK(simulation.game_seconds() == 0);

    const GameClock clock = simulation.clock();
    CHECK(clock.year == 1);
    CHECK(clock.month == 1);
    CHECK(clock.day == 1);
    CHECK(clock.hour == 0);
    CHECK(clock.minute == 0);
}

TEST_CASE("each speed advances one unit of its name per real second", "[simulation]")
{
    {
        Simulation simulation;
        simulation.set_speed(1);
        simulation.advance(1.0);
        CHECK(simulation.game_seconds() == 3600);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 1);
        CHECK(simulation.clock().hour == 1);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(2);
        simulation.advance(1.0);
        CHECK(simulation.game_seconds() == 86400);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 2);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(3);
        simulation.advance(1.0);
        CHECK(simulation.game_seconds() == 604800);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 8);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(4);
        simulation.advance(1.0);
        CHECK(simulation.game_seconds() == 2592000);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 2);
        CHECK(simulation.clock().day == 1);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(5);
        simulation.advance(1.0);
        CHECK(simulation.game_seconds() == 31536000);
        CHECK(simulation.clock().year == 2);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 1);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
}

TEST_CASE("fractional time accumulates", "[simulation]")
{
    Simulation simulation;

    simulation.advance(0.5);
    CHECK(simulation.clock().hour == 0);
    CHECK(simulation.clock().minute == 30);

    simulation.advance(0.5);
    CHECK(simulation.clock().hour == 1);
    CHECK(simulation.clock().minute == 0);
}

TEST_CASE("pause stops the clock and resume restores the speed", "[simulation]")
{
    Simulation simulation;

    simulation.set_speed(3);
    simulation.toggle_pause();
    REQUIRE(simulation.paused());
    CHECK(simulation.speed_index() == 0);

    simulation.advance(100.0);
    CHECK(simulation.game_seconds() == 0);

    simulation.toggle_pause();
    CHECK(simulation.speed_index() == 3);

    simulation.advance(1.0);
    CHECK(simulation.clock().day == 8);
}

TEST_CASE("selecting a speed while paused resumes", "[simulation]")
{
    Simulation simulation;

    simulation.toggle_pause();
    simulation.set_speed(1);

    CHECK_FALSE(simulation.paused());
    CHECK(simulation.speed_index() == 1);
}

TEST_CASE("speed index is clamped", "[simulation]")
{
    Simulation simulation;

    simulation.set_speed(99);
    CHECK(simulation.speed_index() == 5);

    simulation.set_speed(-3);
    CHECK(simulation.speed_index() == 0);
    CHECK(simulation.paused());
}

TEST_CASE("clock rolls into the next day", "[simulation]")
{
    Simulation simulation;

    simulation.advance(24.0);

    const GameClock clock = simulation.clock();
    CHECK(clock.year == 1);
    CHECK(clock.month == 1);
    CHECK(clock.day == 2);
    CHECK(clock.hour == 0);
    CHECK(clock.minute == 0);
    CHECK(simulation.game_seconds() == 86400);
}

TEST_CASE("months are 30 days and years are 365 days", "[simulation]")
{
    Simulation simulation;

    simulation.advance(24.0 * 360.0);
    CHECK(simulation.clock().year == 1);
    CHECK(simulation.clock().month == 13);
    CHECK(simulation.clock().day == 1);

    simulation.advance(24.0 * 5.0);
    CHECK(simulation.clock().year == 2);
    CHECK(simulation.clock().month == 1);
    CHECK(simulation.clock().day == 1);
}

TEST_CASE("advance reports the game seconds it advanced", "[simulation]")
{
    Simulation simulation;

    CHECK(simulation.advance(0.5) == 1800.0);

    simulation.set_speed(2);
    CHECK(simulation.advance(0.5) == 43200.0);

    simulation.toggle_pause();
    CHECK(simulation.advance(1.0) == 0.0);
}
