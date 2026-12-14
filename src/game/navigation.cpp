#include "game/navigation.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <queue>
#include <vector>

namespace
{
struct OpenNode
{
    int f = 0;
    int g = 0;
    std::size_t index = 0;
};

// std::priority_queue pops the "largest" node, so invert the comparison to
// pop the smallest f first, breaking ties by the smaller cell index.
struct OpenNodeWorse
{
    bool operator()(const OpenNode& a, const OpenNode& b) const
    {
        if (a.f != b.f) {
            return a.f > b.f;
        }

        return a.index > b.index;
    }
};

int manhattan_distance(int ax, int az, int bx, int bz)
{
    return std::abs(ax - bx) + std::abs(az - bz);
}
}

bool cell_in_building_footprint(
    const std::vector<BuildingPlacement>& buildings,
    int cell_x,
    int cell_z
)
{
    const std::int64_t x = static_cast<std::int64_t>(cell_x);
    const std::int64_t z = static_cast<std::int64_t>(cell_z);

    for (const BuildingPlacement& placement : buildings)
    {
        const std::int64_t placement_x =
            static_cast<std::int64_t>(placement.cell_x);
        const std::int64_t placement_z =
            static_cast<std::int64_t>(placement.cell_z);

        if (x >= placement_x &&
            x < placement_x + static_cast<std::int64_t>(placement.width_m) &&
            z >= placement_z &&
            z < placement_z + static_cast<std::int64_t>(placement.depth_m))
        {
            return true;
        }
    }

    return false;
}

bool find_grid_path(
    int start_x,
    int start_z,
    int goal_x,
    int goal_z,
    std::uint32_t terrain_cells,
    const std::vector<BuildingPlacement>& buildings,
    const std::set<std::pair<std::uint32_t, std::uint32_t>>& streets,
    std::vector<PathCell>& path
)
{
    path.clear();

    if (terrain_cells == 0)
    {
        return false;
    }

    const std::int64_t terrain_size = static_cast<std::int64_t>(terrain_cells);

    if (start_x < 0 || start_z < 0 || goal_x < 0 || goal_z < 0 ||
        static_cast<std::int64_t>(start_x) >= terrain_size ||
        static_cast<std::int64_t>(start_z) >= terrain_size ||
        static_cast<std::int64_t>(goal_x) >= terrain_size ||
        static_cast<std::int64_t>(goal_z) >= terrain_size)
    {
        return false;
    }

    if (cell_in_building_footprint(buildings, goal_x, goal_z))
    {
        return false;
    }

    const std::size_t side = static_cast<std::size_t>(terrain_cells);
    const std::size_t start_index =
        static_cast<std::size_t>(start_z) * side
        + static_cast<std::size_t>(start_x);
    const std::size_t goal_index =
        static_cast<std::size_t>(goal_z) * side
        + static_cast<std::size_t>(goal_x);

    const std::size_t cell_count = side * side;
    const int max_cost = std::numeric_limits<int>::max();
    const std::size_t no_parent = std::numeric_limits<std::size_t>::max();

    std::vector<int> cost(cell_count, max_cost);
    std::vector<std::size_t> parent(cell_count, no_parent);

    std::priority_queue<OpenNode, std::vector<OpenNode>, OpenNodeWorse> open;
    cost[start_index] = 0;
    open.push(OpenNode{
        manhattan_distance(start_x, start_z, goal_x, goal_z),
        0,
        start_index
    });

    // North, east, south, west so paths are 4-connected with no diagonals.
    const int dx[4] = { 0, 1, 0, -1 };
    const int dz[4] = { -1, 0, 1, 0 };

    while (!open.empty())
    {
        const OpenNode node = open.top();
        open.pop();

        if (node.g != cost[node.index])
        {
            continue;
        }

        if (node.index == goal_index)
        {
            std::vector<PathCell> reversed;
            std::size_t current = goal_index;

            while (true)
            {
                reversed.push_back(PathCell{
                    static_cast<int>(current % side),
                    static_cast<int>(current / side)
                });

                if (current == start_index)
                {
                    break;
                }

                current = parent[current];
            }

            std::reverse(reversed.begin(), reversed.end());
            path = reversed;
            return true;
        }

        const int current_x = static_cast<int>(node.index % side);
        const int current_z = static_cast<int>(node.index / side);

        for (int direction = 0; direction < 4; ++direction)
        {
            const int next_x = current_x + dx[direction];
            const int next_z = current_z + dz[direction];

            if (next_x < 0 || next_z < 0 ||
                static_cast<std::int64_t>(next_x) >= terrain_size ||
                static_cast<std::int64_t>(next_z) >= terrain_size)
            {
                continue;
            }

            if (cell_in_building_footprint(buildings, next_x, next_z))
            {
                continue;
            }

            const std::size_t next_index =
                static_cast<std::size_t>(next_z) * side
                + static_cast<std::size_t>(next_x);

            const bool is_street = streets.count({
                static_cast<std::uint32_t>(next_x),
                static_cast<std::uint32_t>(next_z)
            }) != 0;
            const int step_cost = is_street ? 1 : 4;
            const int next_g = node.g + step_cost;

            if (next_g >= cost[next_index])
            {
                continue;
            }

            cost[next_index] = next_g;
            parent[next_index] = node.index;
            open.push(OpenNode{
                next_g + manhattan_distance(next_x, next_z, goal_x, goal_z),
                next_g,
                next_index
            });
        }
    }

    return false;
}
