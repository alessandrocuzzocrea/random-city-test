#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>

#include <glm/glm.hpp>

#include "game/grid.h"

static void check_world(
    const glm::vec3& actual,
    float expected_x,
    float expected_y,
    float expected_z
)
{
    CHECK(actual.x == Catch::Approx(expected_x).margin(0.0001f));
    CHECK(actual.y == Catch::Approx(expected_y).margin(0.0001f));
    CHECK(actual.z == Catch::Approx(expected_z).margin(0.0001f));
}

TEST_CASE("grid exposes centered cell bounds", "[grid]")
{
    CHECK(min_cell_index(1) == 0);
    CHECK(end_cell_index(1) == 1);

    CHECK(min_cell_index(2) == -1);
    CHECK(end_cell_index(2) == 1);

    CHECK(min_cell_index(3) == -1);
    CHECK(end_cell_index(3) == 2);

    CHECK(min_cell_index(7) == -3);
    CHECK(end_cell_index(7) == 4);

    CHECK(min_cell_index(16) == -8);
    CHECK(end_cell_index(16) == 8);

    CHECK(min_cell_index(1024) == -512);
    CHECK(end_cell_index(1024) == 512);
}

TEST_CASE("grid centers 1x1 terrain on cell (0,0)", "[grid]")
{
    check_world(cell_position_to_world(0.0f, 0.0f, 1), -0.5f, 0.0f, -0.5f);
    check_world(cell_position_to_world(0.5f, 0.5f, 1), 0.0f, 0.0f, 0.0f);

    CHECK(world_to_cell(0.0f, 1) == 0);
    CHECK(world_to_cell(-0.5f, 1) == 0);
    CHECK(world_to_cell(0.5f, 1) == 1);
    CHECK(world_to_cell(-0.51f, 1) == -1);
}

TEST_CASE("grid places cell (0,0) beside the origin for 2x2 terrain", "[grid]")
{
    check_world(cell_position_to_world(0.0f, 0.0f, 2), 0.0f, 0.0f, 0.0f);
    check_world(cell_position_to_world(1.0f, 1.0f, 2), 1.0f, 0.0f, 1.0f);
    check_world(cell_position_to_world(-1.0f, -1.0f, 2), -1.0f, 0.0f, -1.0f);

    CHECK(world_to_cell(0.0f, 2) == 0);
    CHECK(world_to_cell(-0.01f, 2) == -1);
    CHECK(world_to_cell(0.99f, 2) == 0);
    CHECK(world_to_cell(1.0f, 2) == 1);
}

TEST_CASE("grid centers 3x3 terrain on cell (0,0)", "[grid]")
{
    check_world(cell_position_to_world(0.0f, 0.0f, 3), -0.5f, 0.0f, -0.5f);
    check_world(cell_position_to_world(0.5f, 0.5f, 3), 0.0f, 0.0f, 0.0f);
    check_world(cell_position_to_world(-1.0f, -1.0f, 3), -1.5f, 0.0f, -1.5f);
    check_world(cell_position_to_world(1.0f, 1.0f, 3), 0.5f, 0.0f, 0.5f);

    CHECK(world_to_cell(0.0f, 3) == 0);
    CHECK(world_to_cell(-0.5f, 3) == 0);
    CHECK(world_to_cell(-0.51f, 3) == -1);
    CHECK(world_to_cell(0.5f, 3) == 1);
    CHECK(world_to_cell(1.4f, 3) == 1);
}

TEST_CASE("grid conversion handles 1024 cells", "[grid]")
{
    check_world(cell_position_to_world(0.0f, 0.0f, 1024), 0.0f, 0.0f, 0.0f);
    check_world(cell_position_to_world(-512.0f, -512.0f, 1024), -512.0f, 0.0f, -512.0f);
    check_world(cell_position_to_world(512.0f, 512.0f, 1024), 512.0f, 0.0f, 512.0f);

    CHECK(world_to_cell(-512.0f, 1024) == -512);
    CHECK(world_to_cell(0.0f, 1024) == 0);
    CHECK(world_to_cell(511.999f, 1024) == 511);
    CHECK(world_to_cell(512.0f, 1024) == 512);
    CHECK(world_to_cell(-512.001f, 1024) == -513);
}
