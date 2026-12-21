#pragma once

class GameState;
class Simulation;

bool draw_game_menu(Simulation& simulation);
void draw_game_time(
    Simulation& simulation,
    const GameState& game_state,
    double fps,
    bool show_fps_counter
);
