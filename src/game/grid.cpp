#include "game/grid.h"

#include <cmath>

glm::vec3 cell_position_to_world(
    float cell_x,
    float cell_z,
    std::uint32_t terrain_cells
)
{
    const float half = static_cast<float>(terrain_cells) * 0.5f;
    return glm::vec3(
        (cell_x - half) * kCellSize,
        0.0f,
        (cell_z - half) * kCellSize
    );
}

std::int64_t world_to_cell(
    float world_coord,
    std::uint32_t terrain_cells
)
{
    const float half = static_cast<float>(terrain_cells) * 0.5f;
    const float boundary_epsilon = 0.0005f;
    return static_cast<std::int64_t>(
        std::floor(world_coord / kCellSize + half + boundary_epsilon)
    );
}
