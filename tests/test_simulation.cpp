#include <catch2/catch_test_macros.hpp>

#include "game/simulation.h"

TEST_CASE("simulation starts at normal speed on year 1 month 1 day 1 00:00", "[simulation]")
{
    Simulation simulation;

    REQUIRE_FALSE(simulation.paused());
    CHECK(simulation.speed_index() == 1);
    CHECK(simulation.game_minutes_per_real_second() == 1.0);
    CHECK(simulation.game_minutes() == 0);

    const GameClock clock = simulation.clock();
    CHECK(clock.year == 1);
    CHECK(clock.month == 1);
    CHECK(clock.day == 1);
    CHECK(clock.hour == 0);
    CHECK(clock.minute == 0);
}

TEST_CASE("normal speed advances one game minute per real second", "[simulation]")
{
    Simulation simulation;

    simulation.advance(1.0);
    CHECK(simulation.clock().day == 1);
    CHECK(simulation.clock().hour == 0);
    CHECK(simulation.clock().minute == 1);

    simulation.advance(59.0);
    CHECK(simulation.clock().day == 1);
    CHECK(simulation.clock().hour == 1);
    CHECK(simulation.clock().minute == 0);

    simulation.advance(23.0 * 60.0);
    CHECK(simulation.clock().day == 2);
    CHECK(simulation.clock().hour == 0);
    CHECK(simulation.clock().minute == 0);
}

TEST_CASE("each speed advances one unit of its name per real second", "[simulation]")
{
    {
        Simulation simulation;
        simulation.set_speed(1);
        simulation.advance(1.0);
        CHECK(simulation.game_minutes() == 1);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 1);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 1);
    }
    {
        Simulation simulation;
        simulation.set_speed(2);
        simulation.advance(1.0);
        CHECK(simulation.game_minutes() == 60);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 1);
        CHECK(simulation.clock().hour == 1);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(3);
        simulation.advance(1.0);
        CHECK(simulation.game_minutes() == 1440);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 2);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(4);
        simulation.advance(1.0);
        CHECK(simulation.game_minutes() == 10080);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 8);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(5);
        simulation.advance(1.0);
        CHECK(simulation.game_minutes() == 43200);
        CHECK(simulation.clock().year == 1);
        CHECK(simulation.clock().month == 2);
        CHECK(simulation.clock().day == 1);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
    {
        Simulation simulation;
        simulation.set_speed(6);
        simulation.advance(1.0);
        CHECK(simulation.game_minutes() == 525600);
        CHECK(simulation.clock().year == 2);
        CHECK(simulation.clock().month == 1);
        CHECK(simulation.clock().day == 1);
        CHECK(simulation.clock().hour == 0);
        CHECK(simulation.clock().minute == 0);
    }
}

TEST_CASE("time advances in whole minutes", "[simulation]")
{
    Simulation simulation;

    CHECK(simulation.advance(0.5) == 0);
    CHECK(simulation.game_minutes() == 0);
    CHECK(simulation.clock().minute == 0);

    CHECK(simulation.advance(0.5) == 1);
    CHECK(simulation.game_minutes() == 1);
    CHECK(simulation.clock().minute == 1);
}

TEST_CASE("fractional time accumulates", "[simulation]")
{
    Simulation simulation;

    CHECK(simulation.advance(1.5) == 1);
    CHECK(simulation.clock().minute == 1);

    CHECK(simulation.advance(0.5) == 1);
    CHECK(simulation.clock().minute == 2);
}

TEST_CASE("pause stops the clock and resume restores the speed", "[simulation]")
{
    Simulation simulation;

    simulation.set_speed(4);
    simulation.toggle_pause();
    REQUIRE(simulation.paused());
    CHECK(simulation.speed_index() == 0);

    simulation.advance(100.0);
    CHECK(simulation.game_minutes() == 0);

    simulation.toggle_pause();
    CHECK(simulation.speed_index() == 4);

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
    CHECK(simulation.speed_index() == 6);

    simulation.set_speed(-3);
    CHECK(simulation.speed_index() == 0);
    CHECK(simulation.paused());
}

TEST_CASE("months are 30 days and years are 365 days", "[simulation]")
{
    Simulation simulation;
    simulation.set_speed(2);

    simulation.advance(24.0 * 360.0);
    CHECK(simulation.clock().year == 1);
    CHECK(simulation.clock().month == 13);
    CHECK(simulation.clock().day == 1);

    simulation.advance(24.0 * 5.0);
    CHECK(simulation.clock().year == 2);
    CHECK(simulation.clock().month == 1);
    CHECK(simulation.clock().day == 1);
}

TEST_CASE("advance reports the game minutes it advanced", "[simulation]")
{
    Simulation simulation;

    CHECK(simulation.advance(2.0) == 2);

    simulation.set_speed(3);
    CHECK(simulation.advance(0.5) == 720);

    simulation.toggle_pause();
    CHECK(simulation.advance(1.0) == 0);
}
