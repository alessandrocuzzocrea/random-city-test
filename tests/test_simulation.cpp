#include <catch2/catch_test_macros.hpp>

#include "game/simulation.h"

TEST_CASE("simulation starts running at 1x on day 1 at 06:00", "[simulation]")
{
    Simulation simulation;

    REQUIRE_FALSE(simulation.paused());
    CHECK(simulation.speed_index() == 1);
    CHECK(simulation.speed_multiplier() == 1.0);
    CHECK(simulation.game_seconds() == 21600);

    const GameClock clock = simulation.clock();
    CHECK(clock.day == 1);
    CHECK(clock.hour == 6);
    CHECK(clock.minute == 0);
}

TEST_CASE("1x advances one game minute per real second", "[simulation]")
{
    Simulation simulation;

    simulation.advance(1.0);

    const GameClock clock = simulation.clock();
    CHECK(clock.day == 1);
    CHECK(clock.hour == 6);
    CHECK(clock.minute == 1);
}

TEST_CASE("speed multipliers scale the clock", "[simulation]")
{
    Simulation fast;
    fast.set_speed(4);
    fast.advance(0.125);

    const GameClock fast_clock = fast.clock();
    CHECK(fast_clock.hour == 6);
    CHECK(fast_clock.minute == 1);

    Simulation double_speed;
    double_speed.set_speed(2);
    double_speed.advance(0.5);

    const GameClock double_clock = double_speed.clock();
    CHECK(double_clock.hour == 6);
    CHECK(double_clock.minute == 1);
}

TEST_CASE("fractional time accumulates", "[simulation]")
{
    Simulation simulation;

    simulation.advance(0.5);
    CHECK(simulation.clock().minute == 0);

    simulation.advance(0.5);
    CHECK(simulation.clock().minute == 1);
}

TEST_CASE("pause stops the clock and resume restores the speed", "[simulation]")
{
    Simulation simulation;

    simulation.set_speed(3);
    simulation.toggle_pause();
    REQUIRE(simulation.paused());
    CHECK(simulation.speed_index() == 0);

    simulation.advance(100.0);
    CHECK(simulation.game_seconds() == 21600);

    simulation.toggle_pause();
    CHECK(simulation.speed_index() == 3);

    simulation.advance(0.25);
    CHECK(simulation.clock().minute == 1);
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
    CHECK(simulation.speed_index() == 4);

    simulation.set_speed(-3);
    CHECK(simulation.speed_index() == 0);
    CHECK(simulation.paused());
}

TEST_CASE("clock rolls into the next day", "[simulation]")
{
    Simulation simulation;

    simulation.advance(1080.0);

    const GameClock clock = simulation.clock();
    CHECK(clock.day == 2);
    CHECK(clock.hour == 0);
    CHECK(clock.minute == 0);
    CHECK(simulation.game_seconds() == 21600 + 64800);
}

TEST_CASE("advance reports the game seconds it advanced", "[simulation]")
{
    Simulation simulation;

    CHECK(simulation.advance(0.5) == 30.0);

    simulation.set_speed(2);
    CHECK(simulation.advance(0.5) == 60.0);

    simulation.toggle_pause();
    CHECK(simulation.advance(1.0) == 0.0);
}
