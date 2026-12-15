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
    // 0 is paused; 1-5 are hours, days, weeks, months, years per real second
    static constexpr int SPEED_COUNT = 6;

    void toggle_pause();
    void set_speed(int index);
    bool paused() const;
    int speed_index() const;
    double game_seconds_per_real_second() const;
    GameClock clock() const;
    std::int64_t game_seconds() const;

    // Returns the game seconds advanced by this call; 0 when paused.
    double advance(double real_seconds);

private:
    int current_speed_index = 1;
    int last_running_speed_index = 1;
    double pending_game_seconds = 0.0;
    std::int64_t elapsed_game_seconds = 0;
};
