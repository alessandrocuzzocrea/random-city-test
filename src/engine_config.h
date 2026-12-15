#pragma once

#include <filesystem>
#include <string>

struct EngineConfig {
    float fov = 60.0f;
    bool agent_simulation = true;
};

bool load_engine_config(
    const std::filesystem::path& path,
    EngineConfig& config,
    std::string& error
);
