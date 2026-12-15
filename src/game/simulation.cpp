#include "game/simulation.h"

namespace
{
constexpr double SECONDS_PER_HOUR = 3600.0;
constexpr double SECONDS_PER_DAY = SECONDS_PER_HOUR * 24.0;
constexpr double SECONDS_PER_WEEK = SECONDS_PER_DAY * 7.0;
constexpr double SECONDS_PER_MONTH = SECONDS_PER_DAY * 30.0;
constexpr double SECONDS_PER_YEAR = SECONDS_PER_DAY * 365.0;

constexpr double GAME_SECONDS_PER_REAL_SECOND[Simulation::SPEED_COUNT] = {
    0.0,
    SECONDS_PER_HOUR,
    SECONDS_PER_DAY,
    SECONDS_PER_WEEK,
    SECONDS_PER_MONTH,
    SECONDS_PER_YEAR,
};
}

void Simulation::toggle_pause()
{
    if (current_speed_index == 0) {
        set_speed(last_running_speed_index);
    } else {
        set_speed(0);
    }
}

void Simulation::set_speed(int index)
{
    if (index < 0) {
        index = 0;
    }
    if (index >= SPEED_COUNT) {
        index = SPEED_COUNT - 1;
    }

    current_speed_index = index;
    if (index != 0) {
        last_running_speed_index = index;
    }
}

bool Simulation::paused() const
{
    return current_speed_index == 0;
}

int Simulation::speed_index() const
{
    return current_speed_index;
}

double Simulation::game_seconds_per_real_second() const
{
    return GAME_SECONDS_PER_REAL_SECOND[current_speed_index];
}

GameClock Simulation::clock() const
{
    GameClock result;
    result.day = static_cast<int>(elapsed_game_seconds / 86400) + 1;
    result.hour = static_cast<int>((elapsed_game_seconds % 86400) / 3600);
    result.minute = static_cast<int>((elapsed_game_seconds % 3600) / 60);
    return result;
}

std::int64_t Simulation::game_seconds() const
{
    return elapsed_game_seconds;
}

double Simulation::advance(double real_seconds)
{
    if (game_seconds_per_real_second() <= 0.0 || real_seconds <= 0.0) {
        return 0.0;
    }

    const double game_seconds =
        real_seconds * game_seconds_per_real_second();

    pending_game_seconds += game_seconds;

    const std::int64_t whole_seconds =
        static_cast<std::int64_t>(pending_game_seconds);
    pending_game_seconds -= static_cast<double>(whole_seconds);
    elapsed_game_seconds += whole_seconds;

    return game_seconds;
}
