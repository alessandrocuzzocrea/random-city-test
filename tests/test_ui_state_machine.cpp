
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
