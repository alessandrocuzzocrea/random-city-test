#include "game/simulation.h"

namespace
{
constexpr std::int64_t MINUTES_PER_HOUR = 60;
constexpr std::int64_t MINUTES_PER_DAY = 24 * MINUTES_PER_HOUR;
constexpr std::int64_t MINUTES_PER_WEEK = 7 * MINUTES_PER_DAY;
constexpr std::int64_t DAYS_PER_MONTH = 30;
constexpr std::int64_t DAYS_PER_YEAR = 12 * DAYS_PER_MONTH;
constexpr std::int64_t MINUTES_PER_MONTH = DAYS_PER_MONTH * MINUTES_PER_DAY;
constexpr std::int64_t MINUTES_PER_YEAR = DAYS_PER_YEAR * MINUTES_PER_DAY;

constexpr double GAME_MINUTES_PER_REAL_SECOND[Simulation::SPEED_COUNT] = {
    0.0,
    1.0,
    static_cast<double>(MINUTES_PER_HOUR),
    static_cast<double>(MINUTES_PER_DAY),
    static_cast<double>(MINUTES_PER_WEEK),
    static_cast<double>(Simulation::MINUTES_PER_MONTH),
    static_cast<double>(MINUTES_PER_YEAR),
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

double Simulation::game_minutes_per_real_second() const
{
    return GAME_MINUTES_PER_REAL_SECOND[current_speed_index];
}

GameClock Simulation::clock() const
{
    const std::int64_t total_days = elapsed_game_minutes / MINUTES_PER_DAY;
    const std::int64_t day_of_year = total_days % DAYS_PER_YEAR;
    const std::int64_t minute_of_day = elapsed_game_minutes % MINUTES_PER_DAY;

    GameClock result;
    result.year = static_cast<int>(total_days / DAYS_PER_YEAR) + 1;
    result.month = static_cast<int>(day_of_year / DAYS_PER_MONTH) + 1;
    result.day = static_cast<int>(day_of_year % DAYS_PER_MONTH) + 1;
    result.hour = static_cast<int>(minute_of_day / MINUTES_PER_HOUR);
    result.minute = static_cast<int>(minute_of_day % MINUTES_PER_HOUR);
    return result;
}

std::int64_t Simulation::game_minutes() const
{
    return elapsed_game_minutes;
}

std::int64_t Simulation::advance(double real_seconds)
{
    if (game_minutes_per_real_second() <= 0.0 || real_seconds <= 0.0) {
        return 0;
    }

    const double game_minutes =
        real_seconds * game_minutes_per_real_second();

    pending_game_minutes += game_minutes;

    const std::int64_t whole_minutes =
        static_cast<std::int64_t>(pending_game_minutes);
    pending_game_minutes -= static_cast<double>(whole_minutes);
    elapsed_game_minutes += whole_minutes;

    return whole_minutes;
}
