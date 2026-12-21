#pragma once

class GameState;
class Simulation;
struct EngineState;

bool draw_game_menu(Simulation& simulation, EngineState& engine_state);
void draw_game_time(
    Simulation& simulation,
    const GameState& game_state,
    double fps,
    bool show_fps_counter
);
