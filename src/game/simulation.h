#pragma once

#include <cstdint>

struct GameClock
{
    int day = 1;
    int hour = 6;
    int minute = 0;
};

class Simulation
{
public:
    // 0 is paused; 1-4 are 1x, 2x, 4x, 8x
    static constexpr int SPEED_COUNT = 5;
    static constexpr double GAME_SECONDS_PER_REAL_SECOND = 60.0;

    void toggle_pause();
    void set_speed(int index);
    bool paused() const;
    int speed_index() const;
    double speed_multiplier() const;
    GameClock clock() const;
    std::int64_t game_seconds() const;

    // Returns the game seconds advanced by this call; 0 when paused.
    double advance(double real_seconds);

private:
    int current_speed_index = 1;
    int last_running_speed_index = 1;
    double pending_game_seconds = 0.0;
    std::int64_t elapsed_game_seconds = 6 * 3600;
};
