#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <glm/glm.hpp>

#include "gfx/camera.h"

TEST_CASE("Camera center ray hits the ground at look target", "[camera]")
{
    Camera camera(glm::vec3(0.0f, 10.0f, 10.0f), glm::vec3(0.0f, 0.0f, 0.0f));

    glm::vec3 ground(999.0f, 999.0f, 999.0f);
    bool hit = camera.intersectGroundPlane(
        400.0f,
        300.0f,
        800.0f,
        600.0f,
        ground
    );

    REQUIRE(hit);
    CHECK(ground.y == 0.0f);
    CHECK(ground.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(ground.z == Catch::Approx(0.0f).margin(0.001f));
}

TEST_CASE("Camera ray right of center hits the ground on the right", "[camera]")
{
    Camera camera(glm::vec3(0.0f, 10.0f, 10.0f), glm::vec3(0.0f, 0.0f, 0.0f));

    glm::vec3 ground(999.0f, 999.0f, 999.0f);
    bool hit = camera.intersectGroundPlane(
        600.0f,
        300.0f,
        800.0f,
        600.0f,
        ground
    );

    REQUIRE(hit);
    CHECK(ground.x > 0.0f);
}

TEST_CASE("Camera horizontal ray does not hit the ground", "[camera]")
{
    Camera camera(glm::vec3(0.0f, 10.0f, 10.0f), glm::vec3(0.0f, 10.0f, 0.0f));

    glm::vec3 ground(999.0f, 999.0f, 999.0f);
    bool hit = camera.intersectGroundPlane(
        400.0f,
        300.0f,
        800.0f,
        600.0f,
        ground
    );

    CHECK_FALSE(hit);
}

TEST_CASE("Camera FOV changes projection and picking consistently", "[camera]")
{
    Camera narrow(
        glm::vec3(0.0f, 10.0f, 10.0f),
        glm::vec3(0.0f, 0.0f, 0.0f),
        30.0f
    );
    Camera wide(
        glm::vec3(0.0f, 10.0f, 10.0f),
        glm::vec3(0.0f, 0.0f, 0.0f),
        90.0f
    );

    glm::vec3 narrow_center(0.0f);
    glm::vec3 wide_center(0.0f);
    REQUIRE(narrow.intersectGroundPlane(
        400.0f, 300.0f, 800.0f, 600.0f, narrow_center));
    REQUIRE(wide.intersectGroundPlane(
        400.0f, 300.0f, 800.0f, 600.0f, wide_center));
    CHECK(narrow_center.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(narrow_center.z == Catch::Approx(0.0f).margin(0.001f));
    CHECK(wide_center.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(wide_center.z == Catch::Approx(0.0f).margin(0.001f));

    const glm::vec4 narrow_probe =
        narrow.viewProjection(1.0f) * glm::vec4(0.0f, 1.0f, 0.0f, 1.0f);
    const glm::vec4 wide_probe =
        wide.viewProjection(1.0f) * glm::vec4(0.0f, 1.0f, 0.0f, 1.0f);
    const float narrow_ndc_y = narrow_probe.y / narrow_probe.w;
    const float wide_ndc_y = wide_probe.y / wide_probe.w;
    CHECK(std::abs(narrow_ndc_y) > std::abs(wide_ndc_y));

    glm::vec3 narrow_off_center(0.0f);
    glm::vec3 wide_off_center(0.0f);
    REQUIRE(narrow.intersectGroundPlane(
        600.0f, 300.0f, 800.0f, 600.0f, narrow_off_center));
    REQUIRE(wide.intersectGroundPlane(
        600.0f, 300.0f, 800.0f, 600.0f, wide_off_center));
    CHECK(glm::length(narrow_off_center - wide_off_center) > 0.1f);
}

TEST_CASE("Camera focus points a level camera at the target", "[camera]")
{
    Camera camera(glm::vec3(0.0f, 10.0f, 0.0f), glm::vec3(0.0f, 10.0f, -1.0f));
    camera.focus_on(glm::vec3(4.0f, 0.0f, 2.0f));

    glm::vec3 ground(999.0f, 999.0f, 999.0f);
    const bool hit = camera.intersectGroundPlane(
        400.0f,
        300.0f,
        800.0f,
        600.0f,
        ground
    );

    REQUIRE(hit);
    CHECK(ground.y == Catch::Approx(0.0f).margin(0.001f));
    CHECK(ground.x == Catch::Approx(4.0f).margin(0.001f));
    CHECK(ground.z == Catch::Approx(2.0f).margin(0.001f));
}
