#pragma once

#include <filesystem>
#include <string>

struct GameConfig {
    float fov = 60.0f;
    bool agent_simulation = true;
    bool show_fps_counter = true;
    int default_speed = 1;
};

bool load_game_config(
    const std::filesystem::path& path,
    GameConfig& config,
    std::string& error
);
