#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstdlib>
#include <set>
#include <utility>
#include <vector>

#include "game/navigation.h"

static BuildingPlacement testHelperMakePlacement(
    std::int64_t cell_x,
    std::int64_t cell_z,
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
        testHelperMakePlacement(-3, -4, 4, 4)
    };
    const std::set<std::pair<std::int64_t, std::int64_t>> streets;

    std::vector<PathCell> path;
    const bool found = find_grid_path(
        -6, -2, 4, -2, 16, buildings, streets, nullptr, path);

    REQUIRE(found);
    REQUIRE(path.size() > 11);
    CHECK(path.front().x == -6);
    CHECK(path.front().z == -2);
    CHECK(path.back().x == 4);
    CHECK(path.back().z == -2);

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
    std::set<std::pair<std::int64_t, std::int64_t>> streets;

    for (std::int64_t x = -7; x <= 2; ++x) {
        streets.emplace(x, -4);
    }

    std::vector<PathCell> path;
    const bool found = find_grid_path(
        -7, -3, 2, -3, 16, buildings, streets, nullptr, path);

    REQUIRE(found);
    REQUIRE(path.size() == 12);
    CHECK(path[0].x == -7);
    CHECK(path[0].z == -3);
    CHECK(path[1].x == -7);
    CHECK(path[1].z == -4);
    CHECK(path[10].x == 2);
    CHECK(path[10].z == -4);
    CHECK(path[11].x == 2);
    CHECK(path[11].z == -3);
}

TEST_CASE("grid path rejects blocked and unreachable goals", "[navigation]")
{
    const std::set<std::pair<std::int64_t, std::int64_t>> streets;
    std::vector<PathCell> path;

    const std::vector<BuildingPlacement> buildings = {
        testHelperMakePlacement(-3, -4, 4, 4)
    };

    CHECK_FALSE(find_grid_path(
        -6, -2, -2, -3, 16, buildings, streets, nullptr, path));
    CHECK(path.empty());

    CHECK_FALSE(find_grid_path(
        -9, -2, -2, -3, 16, buildings, streets, nullptr, path));
    CHECK(path.empty());

    CHECK_FALSE(find_grid_path(
        -6, -2, 8, -3, 16, buildings, streets, nullptr, path));
    CHECK(path.empty());

    CHECK_FALSE(find_grid_path(
        -6, -2, -2, -3, 0, buildings, streets, nullptr, path));
    CHECK(path.empty());

    std::vector<BuildingPlacement> wall = {
        testHelperMakePlacement(-3, -8, 1, 16)
    };

    CHECK_FALSE(find_grid_path(
        -7, -3, 2, -3, 16, wall, streets, nullptr, path));
    CHECK(path.empty());
}

TEST_CASE("grid path follows explicit diagonal street links", "[navigation]")
{
    GameState state;
    REQUIRE(state.placeStreetSegment(0, 0, 1, 1, 16));
    REQUIRE(state.placeStreetSegment(1, 1, 2, 2, 16));

    const std::vector<BuildingPlacement> buildings;
    std::vector<PathCell> path;
    const bool found = find_grid_path(
        0,
        0,
        2,
        2,
        16,
        buildings,
        state.streetCells(),
        &state,
        path
    );

    REQUIRE(found);
    REQUIRE(path.size() == 3);
    CHECK(path[0].x == 0);
    CHECK(path[0].z == 0);
    CHECK(path[1].x == 1);
    CHECK(path[1].z == 1);
    CHECK(path[2].x == 2);
    CHECK(path[2].z == 2);
}

TEST_CASE("grid path ignores unlinked diagonal street cells", "[navigation]")
{
    GameState state;
    REQUIRE(state.placeStreet(0, 0, 16));
    REQUIRE(state.placeStreet(1, 1, 16));

    const std::vector<BuildingPlacement> buildings;
    std::vector<PathCell> path;
    const bool found = find_grid_path(
        0,
        0,
        1,
        1,
        16,
        buildings,
        state.streetCells(),
        &state,
        path
    );

    REQUIRE(found);
    REQUIRE(path.size() >= 3);
    for (std::size_t i = 1; i < path.size(); ++i) {
        const int step = std::abs(path[i].x - path[i - 1].x)
            + std::abs(path[i].z - path[i - 1].z);
        CHECK(step == 1);
    }
}
