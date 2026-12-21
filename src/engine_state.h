#pragma once

#include <cstdint>

struct EngineState
{
    bool visualize_depth = false;
    bool visualize_pollution = false;
    std::uint32_t terrain_cells = 0;
};
