#pragma once

#include <cstdint>

#include <glm/glm.hpp>

constexpr float kCellSize = 1.0f;

// Cell coordinates are signed and centered: cell (0, 0) is the cell adjacent
// to the terrain center in the positive direction (the exact center cell for
// odd terrain sizes). For even terrain sizes the origin is the vertex shared
// by the four central cells.

// First valid cell index (inclusive).
std::int64_t min_cell_index(std::uint32_t terrain_cells);

// One past the last valid cell index (exclusive).
std::int64_t end_cell_index(std::uint32_t terrain_cells);

// Converts a continuous cell coordinate to world space.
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
