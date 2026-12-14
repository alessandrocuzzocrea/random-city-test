#pragma once

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

#include "game/game_state.h"

struct PathCell
{
    int x = 0;
    int z = 0;
};

bool cell_in_building_footprint(
    const std::vector<BuildingPlacement>& buildings,
    int cell_x,
    int cell_z
);

bool find_grid_path(
    int start_x,
    int start_z,
    int goal_x,
    int goal_z,
    std::uint32_t terrain_cells,
    const std::vector<BuildingPlacement>& buildings,
    const std::set<std::pair<std::uint32_t, std::uint32_t>>& streets,
    std::vector<PathCell>& path
);
