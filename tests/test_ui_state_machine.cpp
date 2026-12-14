#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <sol/sol.hpp>

#include "engine_state.h"
#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "gfx/camera.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

static BuildingDefinitions make_selection_definitions()
{
    const std::filesystem::path data_root =
        std::filesystem::temp_directory_path()
        / "random_city_test_selection_picking";
    const std::filesystem::path models = data_root / "base" / "models";

    std::filesystem::remove_all(data_root);
    std::filesystem::create_directories(models);

    {
        std::ofstream file(models / "house_1.glb", std::ios::binary);
    }

    {
        std::ofstream file(models / "house_1.lua", std::ios::binary);
        file << "return { display_name = \"House 1\", "
                "footprint = { width = 4, depth = 4 } }";
    }

    EventBus event_bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;
    REQUIRE(definitions.load(lua, event_bus, data_root));

    return definitions;
}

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

void collect_logs(EventBus& bus, std::vector<std::string>& logs)
{
    bus.subscribe([&logs](const Event& event) {
        const auto* log = dynamic_cast<const LogMessage*>(&event);
        if (log != nullptr) {
            logs.push_back(log->message);
        }
    });
}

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

TEST_CASE("UI machine preview and placement", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");
    fixture.engine.terrain_cells = 16;

    std::vector<std::string> logs;
    collect_logs(fixture.bus, logs);

    fixture.ui.begin_placing(&house);
    fixture.ui.update(0.0f, center_input());

    REQUIRE(fixture.ui.preview() != nullptr);
    CHECK(fixture.ui.preview()->name == "house_1");
    CHECK(fixture.ui.preview()->cell_x == 7);
    CHECK(fixture.ui.preview()->cell_z == 7);

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    fixture.ui.update(0.0f, click);

    REQUIRE(fixture.game.buildingPlacements().size() == 1);
    CHECK(fixture.game.buildingPlacements()[0].cell_x == 7);
    CHECK(fixture.ui.top_is(StateKind::Placing));

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placed house_1 at cell (7, 7), occupying 4 x 4 cells");
}

TEST_CASE("UI machine out-of-bounds click is still validated", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");
    fixture.engine.terrain_cells = 10;

    std::vector<std::string> logs;
    collect_logs(fixture.bus, logs);

    fixture.ui.begin_placing(&house);

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    fixture.ui.update(0.0f, click);

    CHECK(fixture.ui.preview() == nullptr);
    CHECK(fixture.game.buildingPlacements().empty());

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placeBuilding: house_1 does not fit at cell (7, 7)");
}

TEST_CASE("UI machine click without hover does nothing", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_placing(&house);

    ScreenInput click = center_input();
    click.mouse_over_ui = true;
    click.confirm_clicked = true;
    fixture.ui.update(0.0f, click);

    CHECK_FALSE(fixture.ui.hover().has_value());
    CHECK(fixture.game.buildingPlacements().empty());
}

TEST_CASE("hover picks the agent under the cursor ray", "[ui_fsm]")
{
    GameState game;
    EventBus bus;
    REQUIRE(game.spawnAgent(AgentKind::Person, 5.0, 5.0, 64, bus));

    Camera camera(glm::vec3(5.0f, 10.0f, 15.0f), glm::vec3(5.0f, 0.9f, 5.0f));
    HoverCell cell;
    cell.x = 5;
    cell.z = 5;

    const Agent* hovered =
        find_hovered_agent(game.agents(), cell, camera, center_input());

    REQUIRE(hovered != nullptr);
    CHECK(hovered == &game.agents()[0]);
}

TEST_CASE("hover picks the agent standing on the hovered cell", "[ui_fsm]")
{
    GameState game;
    EventBus bus;
    REQUIRE(game.spawnAgent(AgentKind::Person, 5.0, 5.0, 64, bus));

    Camera camera(glm::vec3(5.0f, 10.0f, 15.0f), glm::vec3(5.0f, 10.0f, 5.0f));
    HoverCell cell;
    cell.x = 5;
    cell.z = 5;

    const Agent* hovered =
        find_hovered_agent(game.agents(), cell, camera, center_input());

    REQUIRE(hovered != nullptr);
    CHECK(hovered == &game.agents()[0]);

    cell.x = 6;
    cell.z = 6;
    CHECK(find_hovered_agent(
        game.agents(), cell, camera, center_input()) == nullptr);
}

TEST_CASE("building footprint picking covers the placement", "[ui_fsm]")
{
    UiFixture fixture;
    const BuildingDefinitions definitions = make_selection_definitions();

    REQUIRE(fixture.game.placeBuilding(
        "base:house_1", 4, 4, 4, 4, 64, fixture.bus));

    for (std::int64_t x = 4; x <= 7; ++x) {
        for (std::int64_t z = 4; z <= 7; ++z) {
            const std::optional<std::size_t> found = find_building_at(
                fixture.game.buildingPlacements(),
                definitions,
                HoverCell{ x, z }
            );

            REQUIRE(found.has_value());
            CHECK(*found == 0);
        }
    }

    CHECK_FALSE(find_building_at(
        fixture.game.buildingPlacements(),
        definitions,
        HoverCell{ 3, 4 }
    ).has_value());
    CHECK_FALSE(find_building_at(
        fixture.game.buildingPlacements(),
        definitions,
        HoverCell{ 8, 4 }
    ).has_value());
}

TEST_CASE("selection picks agents over buildings over terrain", "[ui_fsm]")
{
    UiFixture fixture;
    const BuildingDefinitions definitions = make_selection_definitions();

    REQUIRE(fixture.game.placeBuilding(
        "base:house_1", 4, 4, 4, 4, 64, fixture.bus));

    Selection building_selection = pick_selection(
        fixture.game,
        definitions,
        fixture.camera,
        center_input(),
        HoverCell{ 4, 4 }
    );
    CHECK(building_selection.kind == SelectionKind::Building);
    CHECK(building_selection.index == 0);

    Selection terrain_selection = pick_selection(
        fixture.game,
        definitions,
        fixture.camera,
        center_input(),
        HoverCell{ 10, 10 }
    );
    CHECK(terrain_selection.kind == SelectionKind::Terrain);
    CHECK(terrain_selection.cell_x == 10);
    CHECK(terrain_selection.cell_z == 10);

    REQUIRE(fixture.game.spawnAgent(
        AgentKind::Person, 4.0, 4.0, 64, fixture.bus));

    Camera camera(
        glm::vec3(4.0f, 10.0f, 14.0f),
        glm::vec3(4.0f, 0.9f, 4.0f)
    );

    Selection agent_selection = pick_selection(
        fixture.game,
        definitions,
        camera,
        center_input(),
        HoverCell{ 4, 4 }
    );
    CHECK(agent_selection.kind == SelectionKind::Agent);
    CHECK(agent_selection.index == 0);
}

static ScreenInput input_for_cell(UiFixture& fixture, float cell_x, float cell_z)
{
    const float aspect = 800.0f / 600.0f;
    const glm::mat4 view_projection = fixture.camera.viewProjection(aspect);
    const glm::vec4 clip = view_projection *
        glm::vec4(cell_x + 0.5f, 0.0f, cell_z + 0.5f, 1.0f);
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;

    ScreenInput input;
    input.display_w = 800.0f;
    input.display_h = 600.0f;
    input.mouse_x = (ndc.x * 0.5f + 0.5f) * input.display_w;
    input.mouse_y = (1.0f - (ndc.y * 0.5f + 0.5f)) * input.display_h;
    return input;
}

TEST_CASE("street tool enters street mode without building preview", "[ui_fsm]")
{
    UiFixture fixture;

    fixture.ui.begin_street_tool();

    REQUIRE(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(std::string(fixture.ui.mode_name()) == "street");
    CHECK(fixture.ui.placing() == nullptr);
    CHECK(fixture.ui.preview() == nullptr);
}

TEST_CASE("street tool click paints one cell and stays active", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 7);
    CHECK(fixture.ui.hover()->z == 7);
    CHECK(fixture.game.hasStreet(7, 7));
    CHECK(fixture.game.streetCells().size() == 1);
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.ui.placing() == nullptr);
    CHECK(fixture.ui.preview() == nullptr);
}

TEST_CASE("street tool drag paints the line between hover cells", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);
    REQUIRE(fixture.game.hasStreet(7, 7));

    ScreenInput drag = input_for_cell(fixture, 9.0f, 9.0f);
    drag.confirm_held = true;
    fixture.ui.update(0.0f, drag);

    CHECK(fixture.game.hasStreet(8, 8));
    CHECK(fixture.game.hasStreet(9, 9));
    CHECK_FALSE(fixture.game.hasStreet(8, 7));
    CHECK_FALSE(fixture.game.hasStreet(7, 8));
    CHECK(fixture.game.streetCells().size() == 3);

    ScreenInput release = drag;
    release.confirm_held = false;
    fixture.ui.update(0.0f, release);

    ScreenInput stray_drag = input_for_cell(fixture, 10.0f, 7.0f);
    stray_drag.confirm_held = true;
    fixture.ui.update(0.0f, stray_drag);
    CHECK(fixture.game.streetCells().size() == 3);

    ScreenInput click_again = input_for_cell(fixture, 10.0f, 7.0f);
    click_again.confirm_clicked = true;
    click_again.confirm_held = true;
    fixture.ui.update(0.0f, click_again);
    CHECK(fixture.game.hasStreet(10, 7));
}

TEST_CASE("street tool paints nothing when terrain is too small", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 7;

    fixture.ui.begin_street_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK(fixture.game.streetCells().empty());
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 7);
    CHECK(fixture.ui.hover()->z == 7);
}

TEST_CASE("street tool Esc exits and keeps placed streets", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    fixture.ui.cancel();

    CHECK(fixture.ui.top_is(StateKind::Explore));
    CHECK(fixture.game.hasStreet(7, 7));
}

TEST_CASE("street tool and building placement replace each other", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");

    fixture.ui.begin_placing(&house);
    fixture.ui.begin_street_tool();
    REQUIRE(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.ui.placing() == nullptr);

    fixture.ui.begin_placing(&house);
    REQUIRE(fixture.ui.top_is(StateKind::Placing));
    CHECK(fixture.ui.placing() == &house);

    fixture.ui.begin_street_tool();
    fixture.ui.cancel_street_tool();
    CHECK(fixture.ui.top_is(StateKind::Explore));
}

TEST_CASE("street tool does not paint on a building footprint", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeBuilding(
        "house_1", 4, 4, 7, 7, 16, fixture.bus));

    fixture.ui.begin_street_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK_FALSE(fixture.game.hasStreet(7, 7));
    CHECK(fixture.game.streetCells().empty());
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
}

TEST_CASE("bulldozer enters bulldozer mode without building preview", "[ui_fsm]")
{
    UiFixture fixture;

    fixture.ui.begin_bulldozer_tool();

    REQUIRE(fixture.ui.top_is(StateKind::Bulldozing));
    CHECK(std::string(fixture.ui.mode_name()) == "bulldozer");
    CHECK(fixture.ui.placing() == nullptr);
    CHECK(fixture.ui.preview() == nullptr);
}

TEST_CASE("bulldozer click removes streets and buildings", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeStreet(7, 7, 16));

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK_FALSE(fixture.game.hasStreet(7, 7));
    CHECK(fixture.game.streetCells().empty());
    CHECK(fixture.ui.top_is(StateKind::Bulldozing));

    REQUIRE(fixture.game.placeBuilding(
        "house_1", 4, 4, 7, 7, 16, fixture.bus));

    fixture.ui.update(0.0f, click);

    CHECK(fixture.game.buildingPlacements().empty());
}

TEST_CASE("bulldozer drag removes the line between hover cells", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    for (std::int64_t i = 7; i <= 9; ++i) {
        REQUIRE(fixture.game.placeStreet(i, i, 16));
    }
    REQUIRE(fixture.game.placeStreet(8, 7, 16));

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    ScreenInput drag = input_for_cell(fixture, 9.0f, 9.0f);
    drag.confirm_held = true;
    fixture.ui.update(0.0f, drag);

    CHECK_FALSE(fixture.game.hasStreet(7, 7));
    CHECK_FALSE(fixture.game.hasStreet(8, 8));
    CHECK_FALSE(fixture.game.hasStreet(9, 9));
    CHECK(fixture.game.hasStreet(8, 7));
    CHECK(fixture.game.streetCells().size() == 1);
}

TEST_CASE("bulldozer ignores out-of-bounds hover", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeStreet(7, 7, 16));
    fixture.engine.terrain_cells = 7;

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK(fixture.game.hasStreet(7, 7));
    CHECK(fixture.ui.top_is(StateKind::Bulldozing));
}

TEST_CASE("bulldozer Esc exits and keeps changes", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeStreet(7, 7, 16));

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    fixture.ui.cancel();

    CHECK(fixture.ui.top_is(StateKind::Explore));
    CHECK_FALSE(fixture.game.hasStreet(7, 7));
}

TEST_CASE("bulldozer replaces and is replaced by other tools", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");

    fixture.ui.begin_placing(&house);
    fixture.ui.begin_bulldozer_tool();
    REQUIRE(fixture.ui.top_is(StateKind::Bulldozing));

    fixture.ui.begin_street_tool();
    REQUIRE(fixture.ui.top_is(StateKind::StreetPlacing));

    fixture.ui.begin_bulldozer_tool();
    fixture.ui.begin_placing(&house);
    REQUIRE(fixture.ui.top_is(StateKind::Placing));
    CHECK(fixture.ui.placing() == &house);

    fixture.ui.begin_bulldozer_tool();
    fixture.ui.cancel_bulldozer_tool();
    CHECK(fixture.ui.top_is(StateKind::Explore));
}

TEST_CASE("bulldozer follows console and look modal rules", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_bulldozer_tool();

    fixture.ui.mouse_look_begin();
    REQUIRE(fixture.ui.top_is(StateKind::Looking));

    fixture.ui.begin_bulldozer_tool();
    CHECK(fixture.ui.top_is(StateKind::Looking));

    fixture.ui.mouse_look_end();
    REQUIRE(fixture.ui.top_is(StateKind::Bulldozing));

    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.console_open());

    fixture.ui.begin_bulldozer_tool();
    CHECK(fixture.ui.console_open());

    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.top_is(StateKind::Bulldozing));

    fixture.ui.cancel_bulldozer_tool();
    CHECK(fixture.ui.top_is(StateKind::Explore));
}

TEST_CASE("street tool follows console and look modal rules", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.mouse_look_begin();
    REQUIRE(fixture.ui.top_is(StateKind::Looking));

    fixture.ui.begin_street_tool();
    CHECK(fixture.ui.top_is(StateKind::Looking));

    fixture.ui.mouse_look_end();
    REQUIRE(fixture.ui.top_is(StateKind::StreetPlacing));

    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.console_open());

    fixture.ui.begin_street_tool();
    CHECK(fixture.ui.console_open());

    fixture.ui.toggle_console();
    REQUIRE(fixture.ui.top_is(StateKind::StreetPlacing));

    fixture.ui.cancel_street_tool();
    CHECK(fixture.ui.top_is(StateKind::Explore));
}
