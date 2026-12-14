#include "game/grid.h"

#include <cmath>

namespace
{
float world_offset_cells(std::uint32_t terrain_cells)
{
    return terrain_cells % 2 == 0 ? 0.0f : -0.5f;
}
}

std::int64_t min_cell_index(std::uint32_t terrain_cells)
{
    return -static_cast<std::int64_t>(terrain_cells / 2);
}

std::int64_t end_cell_index(std::uint32_t terrain_cells)
{
    return (static_cast<std::int64_t>(terrain_cells) + 1) / 2;
}

glm::vec3 cell_position_to_world(
    float cell_x,
    float cell_z,
    std::uint32_t terrain_cells
)
{
    const float offset = world_offset_cells(terrain_cells);
    return glm::vec3(
        (cell_x + offset) * kCellSize,
        0.0f,
        (cell_z + offset) * kCellSize
    );
}

std::int64_t world_to_cell(
    float world_coord,
    std::uint32_t terrain_cells
)
{
    const float offset = world_offset_cells(terrain_cells);
    const float boundary_epsilon = 0.0005f;
    return static_cast<std::int64_t>(
        std::floor(world_coord / kCellSize - offset + boundary_epsilon)
    );
}
