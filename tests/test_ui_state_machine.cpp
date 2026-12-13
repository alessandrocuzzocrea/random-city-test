#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "engine_state.h"
#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "gfx/camera.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

BuildingDefinition make_definition(const std::string& name)
{
    BuildingDefinition definition;
    definition.name = name;
    definition.display_name = name;
    definition.width_m = 4;
    definition.depth_m = 4;
    return definition;
}

ScreenInput center_input()
{
    ScreenInput input;
    input.mouse_x = 400.0f;
    input.mouse_y = 300.0f;
    input.display_w = 800.0f;
    input.display_h = 600.0f;
    return input;
}

struct UiFixture {
    UiFixture()
        : camera(glm::vec3(20.0f, 14.0f, 20.0f), glm::vec3(8.0f, 0.0f, 8.0f)),
          context{camera, game, engine, bus},
          ui(context)
    {
    }

    Camera camera;
    GameState game;
    EngineState engine;
    EventBus bus;
    UiContext context;
    UiStateMachine ui;
};

TEST_CASE("UI machine root and look cycle", "[ui_fsm]")
{
    UiFixture fixture;

    REQUIRE(fixture.ui.top_is(StateKind::Explore));
    CHECK(std::string(fixture.ui.mode_name()) == "explore");
    CHECK_FALSE(fixture.ui.console_open());
    CHECK(fixture.ui.placing() == nullptr);
    CHECK_FALSE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.preview() == nullptr);

    fixture.ui.mouse_look_begin();
    CHECK(fixture.ui.top_is(StateKind::Looking));
    CHECK(std::string(fixture.ui.mode_name()) == "looking");

    fixture.ui.mouse_look_end();
    CHECK(fixture.ui.top_is(StateKind::Explore));
    CHECK(std::string(fixture.ui.mode_name()) == "explore");
}

TEST_CASE("UI machine look is a push, not a mode swap", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");

    fixture.ui.begin_placing(&house);

    fixture.ui.mouse_look_begin();
    REQUIRE(fixture.ui.top_is(StateKind::Looking));

    fixture.ui.mouse_look_end();
    REQUIRE(fixture.ui.top_is(StateKind::Placing));
    CHECK(fixture.ui.placing() == &house);
}

TEST_CASE("UI machine console restores placing", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");

    fixture.ui.begin_placing(&house);
    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.console_open());
    CHECK(fixture.ui.placing() == nullptr);

    fixture.ui.cancel();
    fixture.ui.mouse_look_begin();
    CHECK(fixture.ui.console_open());

    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.top_is(StateKind::Placing));
    CHECK(fixture.ui.placing() == &house);
}

TEST_CASE("UI machine console discards looking but keeps placing", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");

    fixture.ui.begin_placing(&house);
    fixture.ui.mouse_look_begin();
    REQUIRE(fixture.ui.top_is(StateKind::Looking));

    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.console_open());

    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.top_is(StateKind::Placing));
    CHECK(fixture.ui.placing() == &house);
}

TEST_CASE("UI machine Esc only cancels placing", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");

    fixture.ui.cancel();
    CHECK(fixture.ui.top_is(StateKind::Explore));

    fixture.ui.begin_placing(&house);
    fixture.ui.cancel();
    CHECK(fixture.ui.top_is(StateKind::Explore));

    fixture.ui.begin_placing(&house);
    fixture.ui.toggle_console();
    fixture.ui.cancel();
    CHECK(fixture.ui.console_open());

    fixture.ui.toggle_console();
    CHECK(fixture.ui.top_is(StateKind::Placing));
}

TEST_CASE("UI machine camera moves only in ground modes", "[ui_fsm]")
{
    UiFixture fixture;

    const glm::vec4 probe(1.0f, 2.0f, 3.0f, 1.0f);
    const glm::vec4 before = fixture.camera.viewProjection(1.0f) * probe;

    ScreenInput move;
    move.move.forward = 1.0f;
    fixture.ui.update(1.0f, move);

    const glm::vec4 moved = fixture.camera.viewProjection(1.0f) * probe;
    CHECK(glm::any(glm::notEqual(before, moved)));

    fixture.ui.toggle_console();
    fixture.ui.update(1.0f, move);

    const glm::vec4 after_console =
        fixture.camera.viewProjection(1.0f) * probe;
    CHECK_FALSE(glm::any(glm::notEqual(moved, after_console)));
}

TEST_CASE("UI machine hover only in ground modes", "[ui_fsm]")
{
    UiFixture fixture;
    const ScreenInput input = center_input();

    fixture.ui.update(0.0f, input);
    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 7);
    CHECK(fixture.ui.hover()->z == 7);

    ScreenInput over_ui = input;
    over_ui.mouse_over_ui = true;
    fixture.ui.update(0.0f, over_ui);
    CHECK_FALSE(fixture.ui.hover().has_value());

    fixture.ui.toggle_console();
    fixture.ui.update(0.0f, input);
    CHECK_FALSE(fixture.ui.hover().has_value());

    fixture.ui.toggle_console();
    fixture.ui.mouse_look_begin();
    fixture.ui.update(0.0f, input);
    CHECK_FALSE(fixture.ui.hover().has_value());
}

