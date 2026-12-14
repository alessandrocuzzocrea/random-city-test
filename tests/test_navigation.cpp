#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <utility>
#include <vector>

#include "game/navigation.h"

static BuildingPlacement testHelperMakePlacement(
    std::uint32_t cell_x,
    std::uint32_t cell_z,
    int width_m,
    int depth_m
)
{
    BuildingPlacement placement;
    placement.cell_x = cell_x;
    placement.cell_z = cell_z;
    placement.width_m = width_m;
    placement.depth_m = depth_m;
    return placement;
}

TEST_CASE("grid path avoids building footprints", "[navigation]")
{
    const std::vector<BuildingPlacement> buildings = {
        testHelperMakePlacement(5, 4, 4, 4)
    };
    const std::set<std::pair<std::uint32_t, std::uint32_t>> streets;

    std::vector<PathCell> path;
    const bool found = find_grid_path(
        2, 6, 12, 6, 16, buildings, streets, path);

    REQUIRE(found);
    REQUIRE(path.size() > 11);
    CHECK(path.front().x == 2);
    CHECK(path.front().z == 6);
    CHECK(path.back().x == 12);
    CHECK(path.back().z == 6);

    for (std::size_t i = 0; i < path.size(); ++i) {
        CHECK_FALSE(cell_in_building_footprint(
            buildings, path[i].x, path[i].z));

        if (i > 0) {
            const int step = std::abs(path[i].x - path[i - 1].x)
                + std::abs(path[i].z - path[i - 1].z);
            CHECK(step == 1);
        }
    }
}

TEST_CASE("grid path prefers street cells", "[navigation]")
{
    const std::vector<BuildingPlacement> buildings;
    std::set<std::pair<std::uint32_t, std::uint32_t>> streets;

    for (std::uint32_t x = 1; x <= 10; ++x) {
        streets.emplace(x, 4);
    }

    std::vector<PathCell> path;
    const bool found = find_grid_path(
        1, 5, 10, 5, 16, buildings, streets, path);

    REQUIRE(found);
    REQUIRE(path.size() == 12);
    CHECK(path[0].x == 1);
    CHECK(path[0].z == 5);
    CHECK(path[1].x == 1);
    CHECK(path[1].z == 4);
    CHECK(path[10].x == 10);
    CHECK(path[10].z == 4);
    CHECK(path[11].x == 10);
    CHECK(path[11].z == 5);
}

TEST_CASE("grid path rejects blocked and unreachable goals", "[navigation]")
{
    const std::set<std::pair<std::uint32_t, std::uint32_t>> streets;
    std::vector<PathCell> path;

    const std::vector<BuildingPlacement> buildings = {
        testHelperMakePlacement(5, 4, 4, 4)
    };

    CHECK_FALSE(find_grid_path(
        2, 6, 6, 5, 16, buildings, streets, path));
    CHECK(path.empty());

    CHECK_FALSE(find_grid_path(
        -1, 6, 6, 5, 16, buildings, streets, path));
    CHECK(path.empty());

    CHECK_FALSE(find_grid_path(
        2, 6, 16, 5, 16, buildings, streets, path));
    CHECK(path.empty());

    CHECK_FALSE(find_grid_path(
        2, 6, 2, 6, 0, buildings, streets, path));
    CHECK(path.empty());

    std::vector<BuildingPlacement> wall = {
        testHelperMakePlacement(5, 0, 1, 16)
    };

    CHECK_FALSE(find_grid_path(
        1, 5, 10, 5, 16, wall, streets, path));
    CHECK(path.empty());
}
