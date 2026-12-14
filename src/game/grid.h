#pragma once

#include <cstdint>

#include <glm/glm.hpp>

constexpr float kCellSize = 1.0f;

// Converts a continuous cell coordinate to world space with the terrain
// centered on the world origin.
glm::vec3 cell_position_to_world(
    float cell_x,
    float cell_z,
    std::uint32_t terrain_cells
);

// Converts a world coordinate on one axis to a cell index. Points exactly on a
// cell boundary belong to the higher-index cell.
std::int64_t world_to_cell(
    float world_coord,
    std::uint32_t terrain_cells
);
