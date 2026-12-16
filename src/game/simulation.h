#pragma once

#include <cstdint>

struct GameClock
{
    int year = 1;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
};

class Simulation
{
public:
    // 0 is paused; 1-6 are minutes, hours, days, weeks, months, years per real second
    static constexpr int SPEED_COUNT = 7;
    static constexpr std::int64_t MINUTES_PER_MONTH = 30 * 24 * 60;

    void toggle_pause();
    void set_speed(int index);
    bool paused() const;
    int speed_index() const;
    double game_minutes_per_real_second() const;
    GameClock clock() const;
    std::int64_t game_minutes() const;

    // Returns the whole game minutes advanced by this call; 0 when paused.
    std::int64_t advance(double real_seconds);

private:
    int current_speed_index = 1;
    int last_running_speed_index = 1;
    double pending_game_minutes = 0.0;
    std::int64_t elapsed_game_minutes = 0;
};
