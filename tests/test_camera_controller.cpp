#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string_view>

#include <glm/glm.hpp>

#include "gfx/camera.h"
#include "gfx/camera_controller.h"
#include "gfx/camera_mode.h"
#include "ui/screen_input.h"

static ScreenInput center_input()
{
    ScreenInput input;
    input.mouse_x = 400.0f;
    input.mouse_y = 300.0f;
    input.display_w = 800.0f;
    input.display_h = 600.0f;
    return input;
}

static glm::vec4 view_probe(const Camera& camera)
{
    return camera.viewProjection(1.0f) * glm::vec4(1.0f, 2.0f, 3.0f, 1.0f);
}

static bool same_view(const Camera& camera, const glm::vec4& probe)
{
    return !glm::any(glm::notEqual(view_probe(camera), probe));
}

static bool center_ground(const Camera& camera, glm::vec3& ground)
{
    ground = glm::vec3(0.0f);
    return camera.intersectGroundPlane(400.0f, 300.0f, 800.0f, 600.0f, ground);
}

static glm::vec3 camera_origin(const Camera& camera)
{
    glm::vec3 origin(0.0f);
    glm::vec3 direction(0.0f);
    camera.screenRay(400.0f, 300.0f, 800.0f, 600.0f, origin, direction);
    return origin;
}

TEST_CASE("Camera controller starts in gameplay looking at world origin", "[camera_controller]")
{
    CameraController controller;

    CHECK(controller.mode() == CameraMode::Gameplay);
    CHECK(std::string_view(controller.mode_name()) == std::string_view("gameplay"));
    CHECK_FALSE(controller.looking());

    glm::vec3 ground(0.0f);
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.y == 0.0f);
    CHECK(ground.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(ground.z == Catch::Approx(0.0f).margin(0.001f));
}

TEST_CASE("Gameplay camera pans on ground axes", "[camera_controller]")
{
    const float sqrt_half = std::sqrt(0.5f);
    const float pan_distance = 0.8f * 24.0f * 0.5f;

    {
        CameraController controller;
        ScreenInput input = center_input();
        input.move.forward = 1.0f;
        controller.update(0.5f, input);

        glm::vec3 ground(0.0f);
        REQUIRE(center_ground(controller.active(), ground));
        CHECK(ground.x == Catch::Approx(0.0f - sqrt_half * pan_distance).margin(0.001f));
        CHECK(ground.z == Catch::Approx(0.0f - sqrt_half * pan_distance).margin(0.001f));
    }

    {
        CameraController controller;
        ScreenInput input = center_input();
        input.move.right = 1.0f;
        controller.update(0.5f, input);

        glm::vec3 ground(0.0f);
        REQUIRE(center_ground(controller.active(), ground));
        CHECK(ground.x == Catch::Approx(0.0f + sqrt_half * pan_distance).margin(0.001f));
        CHECK(ground.z == Catch::Approx(0.0f - sqrt_half * pan_distance).margin(0.001f));
    }
}

TEST_CASE("Gameplay camera ignores vertical and mouse look input", "[camera_controller]")
{
    CameraController controller;
    const glm::vec4 before = view_probe(controller.active());

    ScreenInput input = center_input();
    input.move.up = 1.0f;
    controller.update(1.0f, input);
    CHECK(same_view(controller.active(), before));

    controller.mouse_look_begin();
    CHECK_FALSE(controller.looking());
    controller.mouse_moved(25.0f, 10.0f);
    controller.mouse_look_end();

    CHECK(same_view(controller.active(), before));
}

TEST_CASE("Gameplay camera zooms around the center and clamps", "[camera_controller]")
{
    const float sin45 = std::sqrt(0.5f);
    CameraController controller;
    ScreenInput input = center_input();

    input.zoom = 1.0f;
    controller.update(0.0f, input);

    glm::vec3 ground(0.0f);
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(ground.z == Catch::Approx(0.0f).margin(0.001f));
    CHECK(camera_origin(controller.active()).y == Catch::Approx(22.0f * sin45).margin(0.001f));

    input.zoom = 100.0f;
    controller.update(0.0f, input);
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(ground.z == Catch::Approx(0.0f).margin(0.001f));
    CHECK(camera_origin(controller.active()).y == Catch::Approx(6.0f * sin45).margin(0.001f));

    controller.update(0.0f, input);
    CHECK(camera_origin(controller.active()).y == Catch::Approx(6.0f * sin45).margin(0.001f));

    input.zoom = -100.0f;
    controller.update(0.0f, input);
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.x == Catch::Approx(0.0f).margin(0.05f));
    CHECK(ground.z == Catch::Approx(0.0f).margin(0.05f));
    CHECK(camera_origin(controller.active()).y == Catch::Approx(120.0f * sin45).margin(0.001f));

    controller.update(0.0f, input);
    CHECK(camera_origin(controller.active()).y == Catch::Approx(120.0f * sin45).margin(0.001f));
}

TEST_CASE("Gameplay camera ignores zoom over UI", "[camera_controller]")
{
    CameraController controller;
    const glm::vec4 before = view_probe(controller.active());

    ScreenInput input = center_input();
    input.mouse_over_ui = true;
    input.zoom = 5.0f;
    controller.update(0.5f, input);

    CHECK(same_view(controller.active(), before));
}

TEST_CASE("Free camera starts at the previous free view and moves with WASD QE", "[camera_controller]")
{
    CameraController controller;
    controller.switch_mode(CameraMode::Free);

    CHECK(controller.mode() == CameraMode::Free);
    CHECK(std::string_view(controller.mode_name()) == std::string_view("free"));
    CHECK_FALSE(controller.looking());

    glm::vec3 ground(0.0f);
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(ground.z == Catch::Approx(0.0f).margin(0.001f));

    Camera expected(
        glm::vec3(20.0f, 14.0f, 20.0f),
        glm::vec3(0.0f, 0.0f, 0.0f)
    );
    CHECK(same_view(controller.active(), view_probe(expected)));

    const glm::vec3 origin0 = camera_origin(controller.active());

    ScreenInput forward = center_input();
    forward.move.forward = 1.0f;
    controller.update(1.0f, forward);
    const glm::vec3 origin1 = camera_origin(controller.active());
    CHECK(glm::length(origin1 - origin0) == Catch::Approx(3.0f).margin(0.001f));

    ScreenInput up = center_input();
    up.move.up = 1.0f;
    controller.update(1.0f, up);
    const glm::vec3 origin2 = camera_origin(controller.active());
    CHECK(origin2.y - origin1.y == Catch::Approx(3.0f).margin(0.001f));
    CHECK(origin2.x == Catch::Approx(origin1.x).margin(0.001f));
    CHECK(origin2.z == Catch::Approx(origin1.z).margin(0.001f));

    ScreenInput right = center_input();
    right.move.right = 1.0f;
    controller.update(1.0f, right);
    const glm::vec3 origin3 = camera_origin(controller.active());
    const glm::vec3 horizontal(
        origin3.x - origin2.x,
        0.0f,
        origin3.z - origin2.z
    );
    CHECK(glm::length(horizontal) == Catch::Approx(3.0f).margin(0.001f));
    CHECK(origin3.y == Catch::Approx(origin2.y).margin(0.001f));

    const glm::vec4 before_zoom = view_probe(controller.active());
    ScreenInput zoom = center_input();
    zoom.zoom = 5.0f;
    controller.update(0.0f, zoom);
    CHECK(same_view(controller.active(), before_zoom));
}

TEST_CASE("Free camera looks only while the right button is held", "[camera_controller]")
{
    CameraController controller;
    controller.switch_mode(CameraMode::Free);

    const glm::vec4 before = view_probe(controller.active());
    controller.mouse_moved(50.0f, 20.0f);
    CHECK_FALSE(controller.looking());
    CHECK(same_view(controller.active(), before));

    controller.mouse_look_begin();
    CHECK(controller.looking());
    controller.mouse_moved(50.0f, 20.0f);
    CHECK_FALSE(same_view(controller.active(), before));

    const glm::vec4 after_look = view_probe(controller.active());
    controller.mouse_look_end();
    CHECK_FALSE(controller.looking());
    controller.mouse_moved(50.0f, 20.0f);
    CHECK(same_view(controller.active(), after_look));
}

TEST_CASE("Camera controller focus centers the active camera on a ground target", "[camera_controller]")
{
    CameraController controller;

    const glm::vec3 origin_before = camera_origin(controller.active());
    glm::vec3 ground_before(0.0f);
    REQUIRE(center_ground(controller.active(), ground_before));

    controller.focus_on(glm::vec3(12.0f, 0.0f, 16.0f));

    glm::vec3 ground(0.0f);
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.x == Catch::Approx(12.0f).margin(0.01f));
    CHECK(ground.z == Catch::Approx(16.0f).margin(0.01f));

    const glm::vec3 origin = camera_origin(controller.active());
    CHECK(origin.y == Catch::Approx(origin_before.y).margin(0.001f));
    CHECK(ground.x - origin.x
        == Catch::Approx(ground_before.x - origin_before.x).margin(0.01f));
    CHECK(ground.z - origin.z
        == Catch::Approx(ground_before.z - origin_before.z).margin(0.01f));

    // Autofollow: focusing again on a moving target re-centers on it.
    controller.focus_on(glm::vec3(20.0f, 0.0f, 4.0f));
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.x == Catch::Approx(20.0f).margin(0.01f));
    CHECK(ground.z == Catch::Approx(4.0f).margin(0.01f));

    // Free camera with the default downward view centers on the target too.
    controller.switch_mode(CameraMode::Free);
    controller.focus_on(glm::vec3(30.0f, 0.0f, 18.0f));
    REQUIRE(center_ground(controller.active(), ground));
    CHECK(ground.x == Catch::Approx(30.0f).margin(0.01f));
    CHECK(ground.z == Catch::Approx(18.0f).margin(0.01f));
}

TEST_CASE("Camera controller applies configured FOV to both modes", "[camera_controller]")
{
    CameraController normal;
    CameraController wide(90.0f);

    glm::vec3 normal_hit(0.0f);
    glm::vec3 wide_hit(0.0f);
    REQUIRE(normal.active().intersectGroundPlane(
        600.0f, 300.0f, 800.0f, 600.0f, normal_hit));
    REQUIRE(wide.active().intersectGroundPlane(
        600.0f, 300.0f, 800.0f, 600.0f, wide_hit));
    CHECK(glm::length(normal_hit - wide_hit) > 0.1f);

    normal.switch_mode(CameraMode::Free);
    wide.switch_mode(CameraMode::Free);
    REQUIRE(normal.active().intersectGroundPlane(
        600.0f, 300.0f, 800.0f, 600.0f, normal_hit));
    REQUIRE(wide.active().intersectGroundPlane(
        600.0f, 300.0f, 800.0f, 600.0f, wide_hit));
    CHECK(glm::length(normal_hit - wide_hit) > 0.1f);
}

TEST_CASE("Switching modes preserves camera poses and zoom", "[camera_controller]")
{
    CameraController controller;

    ScreenInput zoom = center_input();
    zoom.zoom = 2.0f;
    controller.update(0.0f, zoom);

    ScreenInput pan = center_input();
    pan.move.forward = 1.0f;
    controller.update(0.5f, pan);

    const glm::vec4 gameplay_view = view_probe(controller.active());
    glm::vec3 gameplay_ground(0.0f);
    REQUIRE(center_ground(controller.active(), gameplay_ground));

    controller.switch_mode(CameraMode::Free);
    ScreenInput free_move = center_input();
    free_move.move.right = 1.0f;
    controller.update(1.0f, free_move);
    controller.mouse_look_begin();
    controller.mouse_moved(30.0f, 10.0f);
    REQUIRE(controller.looking());
    const glm::vec4 free_view = view_probe(controller.active());

    controller.switch_mode(CameraMode::Gameplay);
    CHECK(controller.mode() == CameraMode::Gameplay);
    CHECK_FALSE(controller.looking());
    CHECK(same_view(controller.active(), gameplay_view));

    glm::vec3 ground_after(0.0f);
    REQUIRE(center_ground(controller.active(), ground_after));
    CHECK(ground_after.x == Catch::Approx(gameplay_ground.x).margin(0.001f));
    CHECK(ground_after.z == Catch::Approx(gameplay_ground.z).margin(0.001f));

    controller.switch_mode(CameraMode::Gameplay);
    CHECK(same_view(controller.active(), gameplay_view));

    controller.switch_mode(CameraMode::Free);
    CHECK(same_view(controller.active(), free_view));
    CHECK_FALSE(controller.looking());
}
