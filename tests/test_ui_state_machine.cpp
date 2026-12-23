#include <catch2/catch_test_macros.hpp>

#include <cmath>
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
#include "game/grid.h"
#include "gfx/camera.h"
#include "gfx/camera_controller.h"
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
        : camera(),
          context{camera, game, engine, bus},
          ui(context)
    {
    }

    CameraController camera;
    GameState game;
    EngineState engine;
    EventBus bus;
    UiContext context;
    UiStateMachine ui;
};

static ScreenInput input_for_cell(UiFixture& fixture, float cell_x, float cell_z)
{
    const float aspect = 800.0f / 600.0f;
    const glm::mat4 view_projection =
        fixture.camera.active().viewProjection(aspect);
    const glm::vec3 world = cell_position_to_world(
        cell_x + 0.5f,
        cell_z + 0.5f,
        fixture.engine.terrain_cells
    );
    const glm::vec4 clip = view_projection *
        glm::vec4(world.x, world.y, world.z, 1.0f);
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;

    ScreenInput input;
    input.display_w = 800.0f;
    input.display_h = 600.0f;
    input.mouse_x = (ndc.x * 0.5f + 0.5f) * input.display_w;
    input.mouse_y = (1.0f - (ndc.y * 0.5f + 0.5f)) * input.display_h;
    return input;
}

void collect_logs(EventBus& bus, std::vector<std::string>& logs)
{
    bus.subscribe([&logs](const Event& event) {
        const auto* log = dynamic_cast<const LogMessage*>(&event);
        if (log != nullptr) {
            logs.push_back(log->message);
        }
    });
}

TEST_CASE("UI machine root state", "[ui_fsm]")
{
    UiFixture fixture;

    REQUIRE(fixture.ui.top_is(StateKind::Explore));
    CHECK(std::string(fixture.ui.mode_name()) == "explore");
    CHECK_FALSE(fixture.ui.console_open());
    CHECK(fixture.ui.placing() == nullptr);
    CHECK_FALSE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.preview() == nullptr);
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
    CHECK(fixture.ui.console_open());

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

TEST_CASE("UI machine hover only when looking at ground", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;
    const ScreenInput input = center_input();

    fixture.ui.update(0.0f, input);
    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 0);
    CHECK(fixture.ui.hover()->z == 0);

    ScreenInput over_ui = input;
    over_ui.mouse_over_ui = true;
    fixture.ui.update(0.0f, over_ui);
    CHECK_FALSE(fixture.ui.hover().has_value());

    fixture.ui.toggle_console();
    fixture.ui.update(0.0f, input);
    CHECK_FALSE(fixture.ui.hover().has_value());

    fixture.ui.toggle_console();
    fixture.camera.switch_mode(CameraMode::Free);
    fixture.camera.mouse_look_begin();
    fixture.ui.update(0.0f, input);
    CHECK_FALSE(fixture.ui.hover().has_value());

    fixture.camera.mouse_look_end();
    fixture.ui.update(0.0f, input);
    CHECK(fixture.ui.hover().has_value());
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
    CHECK(fixture.ui.preview()->cell_x == -2);
    CHECK(fixture.ui.preview()->cell_z == -2);
    CHECK(fixture.ui.preview()->width_m == house.width_m);
    CHECK(fixture.ui.preview()->depth_m == house.depth_m);

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    fixture.ui.update(0.0f, click);

    REQUIRE(fixture.game.buildingPlacements().size() == 1);
    CHECK(fixture.game.buildingPlacements()[0].cell_x == -2);
    CHECK(fixture.game.buildingPlacements()[0].cell_z == -2);
    CHECK(fixture.ui.top_is(StateKind::Placing));

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placed house_1 at cell (-2, -2), occupying 4 x 4 cells");
}

TEST_CASE("UI machine out-of-bounds click is still validated", "[ui_fsm]")
{
    UiFixture fixture;
    BuildingDefinition house = make_definition("house_1");
    fixture.engine.terrain_cells = 10;

    std::vector<std::string> logs;
    collect_logs(fixture.bus, logs);

    fixture.ui.begin_placing(&house);

    ScreenInput click = input_for_cell(fixture, 4.0f, 4.0f);
    click.confirm_clicked = true;
    fixture.ui.update(0.0f, click);

    CHECK(fixture.ui.preview() == nullptr);
    CHECK(fixture.game.buildingPlacements().empty());

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placeBuilding: house_1 does not fit at cell (2, 2)");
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

    const glm::vec3 world = cell_position_to_world(5.0f, 5.0f, 64);
    Camera camera(
        glm::vec3(world.x, 10.0f, world.z + 10.0f),
        glm::vec3(world.x, 0.9f, world.z)
    );
    HoverCell cell;
    cell.x = 5;
    cell.z = 5;

    const Agent* hovered =
        find_hovered_agent(game.agents(), cell, camera, center_input(), 64);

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
        find_hovered_agent(game.agents(), cell, camera, center_input(), 64);

    REQUIRE(hovered != nullptr);
    CHECK(hovered == &game.agents()[0]);

    cell.x = 6;
    cell.z = 6;
    CHECK(find_hovered_agent(
        game.agents(), cell, camera, center_input(), 64) == nullptr);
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
    fixture.engine.terrain_cells = 64;
    const BuildingDefinitions definitions = make_selection_definitions();

    REQUIRE(fixture.game.placeBuilding(
        "base:house_1", 4, 4, 4, 4, 64, fixture.bus));

    Selection building_selection = pick_selection(
        fixture.game,
        definitions,
        fixture.camera.active(),
        center_input(),
        HoverCell{ 4, 4 },
        fixture.engine.terrain_cells
    );
    CHECK(building_selection.kind == SelectionKind::Building);
    CHECK(building_selection.index == 0);

    Selection terrain_selection = pick_selection(
        fixture.game,
        definitions,
        fixture.camera.active(),
        center_input(),
        HoverCell{ 10, 10 },
        fixture.engine.terrain_cells
    );
    CHECK(terrain_selection.kind == SelectionKind::Terrain);
    CHECK(terrain_selection.cell_x == 10);
    CHECK(terrain_selection.cell_z == 10);

    REQUIRE(fixture.game.spawnAgent(
        AgentKind::Person, 4.0, 4.0, 64, fixture.bus));

    const glm::vec3 world = cell_position_to_world(4.0f, 4.0f, 64);
    Camera camera(
        glm::vec3(world.x, 10.0f, world.z + 10.0f),
        glm::vec3(world.x, 0.9f, world.z)
    );

    Selection agent_selection = pick_selection(
        fixture.game,
        definitions,
        camera,
        center_input(),
        HoverCell{ 4, 4 },
        fixture.engine.terrain_cells
    );
    CHECK(agent_selection.kind == SelectionKind::Agent);
    CHECK(agent_selection.index == 0);
}

TEST_CASE("hover maps centered world coordinates to cells", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 7;

    fixture.ui.update(0.0f, center_input());
    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 0);
    CHECK(fixture.ui.hover()->z == 0);

    fixture.ui.update(0.0f, input_for_cell(fixture, -3.0f, -3.0f));
    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == -3);
    CHECK(fixture.ui.hover()->z == -3);

    fixture.ui.update(0.0f, input_for_cell(fixture, 3.0f, 3.0f));
    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 3);
    CHECK(fixture.ui.hover()->z == 3);
}

static ScreenInput street_press(
    UiFixture& fixture,
    float cell_x,
    float cell_z
)
{
    ScreenInput input = input_for_cell(fixture, cell_x, cell_z);
    input.confirm_clicked = true;
    input.confirm_held = true;
    return input;
}

static ScreenInput street_drag(
    UiFixture& fixture,
    float cell_x,
    float cell_z
)
{
    ScreenInput input = input_for_cell(fixture, cell_x, cell_z);
    input.confirm_held = true;
    return input;
}

static ScreenInput street_release(
    UiFixture& fixture,
    float cell_x,
    float cell_z
)
{
    ScreenInput input = input_for_cell(fixture, cell_x, cell_z);
    input.confirm_released = true;
    input.confirm_held = false;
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
    CHECK(fixture.ui.street_preview() == nullptr);
}

TEST_CASE("street tool previews an equal-span drag and commits on release", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));

    const StreetPreview* one_cell = fixture.ui.street_preview();
    REQUIRE(one_cell != nullptr);
    REQUIRE(one_cell->cells.size() == 1);
    CHECK(one_cell->cells[0].x == 0);
    CHECK(one_cell->cells[0].z == 0);
    CHECK(one_cell->valid);
    CHECK(fixture.game.streetCells().empty());

    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 2.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 5);
    CHECK(preview->valid);

    const std::pair<std::int64_t, std::int64_t> expected[5] = {
        { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 }, { 2, 2 }
    };
    for (std::size_t i = 0; i < 5; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }

    CHECK(fixture.game.streetCells().empty());

    fixture.ui.update(0.0f, street_release(fixture, 2.0f, 2.0f));

    CHECK(fixture.ui.street_preview() == nullptr);
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.game.streetCells().size() == 5);
    for (const std::pair<std::int64_t, std::int64_t>& cell : expected) {
        CHECK(fixture.game.hasStreet(cell.first, cell.second));
    }
    CHECK_FALSE(fixture.game.hasStreet(0, 1));
    CHECK_FALSE(fixture.game.hasStreet(1, 2));
    CHECK(fixture.game.streetTileAt(0, 0) == StreetTile::East);
    CHECK(fixture.game.streetTileAt(1, 0) == StreetTile::Horizontal);
    CHECK(fixture.game.streetTileAt(2, 0) == StreetTile::CornerSouthWest);
    CHECK(fixture.game.streetTileAt(2, 1) == StreetTile::Vertical);
    CHECK(fixture.game.streetTileAt(2, 2) == StreetTile::North);
}

TEST_CASE("street tool drags horizontal-first L for (0,0) to (3,2)", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 3.0f, 2.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 6);
    CHECK(preview->valid);

    const std::pair<std::int64_t, std::int64_t> expected[6] = {
        { 0, 0 }, { 1, 0 }, { 2, 0 },
        { 3, 0 }, { 3, 1 }, { 3, 2 }
    };
    for (std::size_t i = 0; i < 6; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }

    fixture.ui.update(0.0f, street_release(fixture, 3.0f, 2.0f));

    CHECK(fixture.game.streetCells().size() == 6);
    for (const std::pair<std::int64_t, std::int64_t>& cell : expected) {
        CHECK(fixture.game.hasStreet(cell.first, cell.second));
    }
    CHECK_FALSE(fixture.game.hasStreet(0, 1));
    CHECK_FALSE(fixture.game.hasStreet(1, 1));
}

TEST_CASE("street tool follows the cursor path in one drag", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 1.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 2.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 5);
    const std::pair<std::int64_t, std::int64_t> expected[5] = {
        { 0, 0 }, { 1, 0 }, { 1, 1 }, { 1, 2 }, { 2, 2 }
    };
    for (std::size_t i = 0; i < 5; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }

    fixture.ui.update(0.0f, street_release(fixture, 2.0f, 2.0f));
    CHECK(fixture.game.hasStreet(0, 0));
    CHECK(fixture.game.hasStreet(1, 0));
    CHECK(fixture.game.hasStreet(1, 1));
    CHECK(fixture.game.hasStreet(1, 2));
    CHECK(fixture.game.hasStreet(2, 2));
    CHECK_FALSE(fixture.game.hasStreet(2, 0));
    CHECK_FALSE(fixture.game.hasStreet(2, 1));
}

TEST_CASE("one street drag traces an S-curve with corner masks", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 1.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 1.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 3.0f, 1.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 4);
    CHECK(preview->valid);

    const std::pair<std::int64_t, std::int64_t> expected[4] = {
        { 1, 0 }, { 2, 0 }, { 2, 1 }, { 3, 1 }
    };
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }

    CHECK(fixture.game.streetCells().empty());

    fixture.ui.update(0.0f, street_release(fixture, 3.0f, 1.0f));

    REQUIRE(fixture.game.streetCells().size() == 4);
    CHECK(fixture.game.hasStreet(1, 0));
    CHECK(fixture.game.hasStreet(2, 0));
    CHECK(fixture.game.hasStreet(2, 1));
    CHECK(fixture.game.hasStreet(3, 1));
    CHECK(fixture.game.streetTileAt(1, 0) == StreetTile::East);
    CHECK(fixture.game.streetTileAt(2, 0) == StreetTile::CornerSouthWest);
    CHECK(fixture.game.streetTileAt(2, 1) == StreetTile::CornerNorthEast);
    CHECK(fixture.game.streetTileAt(3, 1) == StreetTile::West);
}

TEST_CASE("straight street drag keeps the orthogonal L route", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 0.75f, 0.75f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 2.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 5);
    const std::pair<std::int64_t, std::int64_t> expected[5] = {
        { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 }, { 2, 2 }
    };
    for (std::size_t i = 0; i < 5; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }
}

TEST_CASE("wobbly straight street drag stays on the orthogonal L route", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    const float start_x = 0.5f;
    const float start_z = 2.5f;
    const float end_x = 4.5f;
    const float end_z = 4.5f;
    const float perpendicular_length = std::sqrt(20.0f);
    const float perpendicular_x = -2.0f / perpendicular_length;
    const float perpendicular_z = 4.0f / perpendicular_length;

    fixture.ui.update(0.0f, street_press(
        fixture, start_x - 0.5f, start_z - 0.5f));

    const int steps = 24;
    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const float wobble = 0.35f * std::sin(3.14159265f * t);
        const float u = start_x + 4.0f * t + perpendicular_x * wobble;
        const float v = start_z + 2.0f * t + perpendicular_z * wobble;
        fixture.ui.update(0.0f, street_drag(fixture, u - 0.5f, v - 0.5f));
    }

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 7);
    const std::pair<std::int64_t, std::int64_t> expected[7] = {
        { 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 2 },
        { 4, 2 }, { 4, 3 }, { 4, 4 }
    };
    for (std::size_t i = 0; i < 7; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }

    fixture.ui.update(0.0f, street_release(
        fixture, end_x - 0.5f, end_z - 0.5f));

    REQUIRE(fixture.game.streetCells().size() == 7);
    CHECK_FALSE(fixture.game.hasStreet(1, 3));
    CHECK_FALSE(fixture.game.hasStreet(2, 3));
    CHECK_FALSE(fixture.game.hasStreet(3, 3));
    CHECK_FALSE(fixture.game.hasStreet(1, 4));
    CHECK_FALSE(fixture.game.hasStreet(2, 4));
    CHECK_FALSE(fixture.game.hasStreet(3, 4));
}

TEST_CASE("two street drags build an S-curve with corner masks", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 1.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 0.0f));
    fixture.ui.update(0.0f, street_release(fixture, 2.0f, 0.0f));

    fixture.ui.update(0.0f, street_press(fixture, 2.0f, 1.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 3.0f, 1.0f));
    fixture.ui.update(0.0f, street_release(fixture, 3.0f, 1.0f));

    REQUIRE(fixture.game.streetCells().size() == 4);
    CHECK(fixture.game.hasStreet(1, 0));
    CHECK(fixture.game.hasStreet(2, 0));
    CHECK(fixture.game.hasStreet(2, 1));
    CHECK(fixture.game.hasStreet(3, 1));
    CHECK(fixture.game.streetTileAt(1, 0) == StreetTile::East);
    CHECK(fixture.game.streetTileAt(2, 0) == StreetTile::CornerSouthWest);
    CHECK(fixture.game.streetTileAt(2, 1) == StreetTile::CornerNorthEast);
    CHECK(fixture.game.streetTileAt(3, 1) == StreetTile::West);
}

TEST_CASE("street tool uses horizontal-first route when X span is larger", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 1.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 4);
    const std::pair<std::int64_t, std::int64_t> expected[4] = {
        { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 }
    };
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }

    fixture.ui.update(0.0f, street_release(fixture, 2.0f, 1.0f));
    CHECK(fixture.game.hasStreet(1, 0));
    CHECK(fixture.game.hasStreet(2, 0));
    CHECK(fixture.game.hasStreet(2, 1));
    CHECK_FALSE(fixture.game.hasStreet(0, 1));
    CHECK_FALSE(fixture.game.hasStreet(1, 1));
}

TEST_CASE("street tool uses vertical-first route when Z span is larger", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 1.0f, 2.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    REQUIRE(preview->cells.size() == 4);
    const std::pair<std::int64_t, std::int64_t> expected[4] = {
        { 0, 0 }, { 0, 1 }, { 0, 2 }, { 1, 2 }
    };
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(preview->cells[i].x == expected[i].first);
        CHECK(preview->cells[i].z == expected[i].second);
    }

    fixture.ui.update(0.0f, street_release(fixture, 1.0f, 2.0f));
    CHECK(fixture.game.hasStreet(0, 1));
    CHECK(fixture.game.hasStreet(0, 2));
    CHECK(fixture.game.hasStreet(1, 2));
    CHECK_FALSE(fixture.game.hasStreet(1, 0));
    CHECK_FALSE(fixture.game.hasStreet(1, 1));
}

TEST_CASE("street tool release at the start commits one cell", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    REQUIRE(fixture.ui.street_preview() != nullptr);
    fixture.ui.update(0.0f, street_release(fixture, 0.0f, 0.0f));

    CHECK(fixture.ui.street_preview() == nullptr);
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.ui.placing() == nullptr);
    CHECK(fixture.ui.preview() == nullptr);
    CHECK(fixture.game.hasStreet(0, 0));
    CHECK(fixture.game.streetCells().size() == 1);
}

TEST_CASE("street tool invalid preview across a building commits nothing", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeBuilding(
        "house_1", 4, 4, -1, -1, 16, fixture.bus));

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, -3.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 3.0f, 0.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    CHECK_FALSE(preview->valid);
    CHECK(preview->cells.size() == 7);

    fixture.ui.update(0.0f, street_release(fixture, 3.0f, 0.0f));

    CHECK(fixture.ui.street_preview() == nullptr);
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.game.streetCells().empty());
}

TEST_CASE("street tool clamps the drag endpoint to the terrain edge", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 7;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 4.0f, 4.0f));

    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 4);
    CHECK(fixture.ui.hover()->z == 4);

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    CHECK(preview->valid);
    REQUIRE(preview->cells.size() == 7);
    const HoverCell& last = preview->cells.back();
    CHECK(last.x == 3);
    CHECK(last.z == 3);

    fixture.ui.update(0.0f, street_release(fixture, 4.0f, 4.0f));

    CHECK(fixture.game.hasStreet(3, 3));
    CHECK_FALSE(fixture.game.hasStreet(4, 4));
    CHECK(fixture.game.streetCells().size() == 7);
}

TEST_CASE("street tool release over UI commits nothing", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 2.0f));
    REQUIRE(fixture.ui.street_preview() != nullptr);

    ScreenInput release = street_release(fixture, 2.0f, 2.0f);
    release.mouse_over_ui = true;
    fixture.ui.update(0.0f, release);

    CHECK(fixture.ui.street_preview() == nullptr);
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.game.streetCells().empty());
}

TEST_CASE("street tool lost held state commits nothing", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 2.0f));
    REQUIRE(fixture.ui.street_preview() != nullptr);

    ScreenInput lost = input_for_cell(fixture, 2.0f, 2.0f);
    fixture.ui.update(0.0f, lost);

    CHECK(fixture.ui.street_preview() == nullptr);
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.game.streetCells().empty());
}

TEST_CASE("street tool Escape cancels an active drag before exiting", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 2.0f));
    REQUIRE(fixture.ui.street_preview() != nullptr);

    fixture.ui.cancel();

    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    CHECK(fixture.ui.street_preview() == nullptr);
    CHECK(fixture.game.streetCells().empty());

    fixture.ui.cancel();

    CHECK(fixture.ui.top_is(StateKind::Explore));
}

TEST_CASE("street tool drag across existing streets commits new cells", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeStreet(1, 0, 16));

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_drag(fixture, 2.0f, 0.0f));

    const StreetPreview* preview = fixture.ui.street_preview();
    REQUIRE(preview != nullptr);
    CHECK(preview->valid);
    REQUIRE(preview->cells.size() == 3);

    fixture.ui.update(0.0f, street_release(fixture, 2.0f, 0.0f));

    CHECK(fixture.game.hasStreet(0, 0));
    CHECK(fixture.game.hasStreet(1, 0));
    CHECK(fixture.game.hasStreet(2, 0));
    CHECK(fixture.game.streetCells().size() == 3);
}

TEST_CASE("street tool paints nothing when terrain is too small", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 7;

    fixture.ui.begin_street_tool();

    ScreenInput click = input_for_cell(fixture, 4.0f, 4.0f);
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK(fixture.game.streetCells().empty());
    CHECK(fixture.ui.street_preview() == nullptr);
    CHECK(fixture.ui.top_is(StateKind::StreetPlacing));
    REQUIRE(fixture.ui.hover().has_value());
    CHECK(fixture.ui.hover()->x == 4);
    CHECK(fixture.ui.hover()->z == 4);
}

TEST_CASE("street tool Esc exits and keeps placed streets", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    fixture.ui.begin_street_tool();

    fixture.ui.update(0.0f, street_press(fixture, 0.0f, 0.0f));
    fixture.ui.update(0.0f, street_release(fixture, 0.0f, 0.0f));

    fixture.ui.cancel();

    CHECK(fixture.ui.top_is(StateKind::Explore));
    CHECK(fixture.game.hasStreet(0, 0));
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

TEST_CASE("street tool does not start on a building footprint", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeBuilding(
        "house_1", 4, 4, -1, -1, 16, fixture.bus));

    fixture.ui.begin_street_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK_FALSE(fixture.game.hasStreet(0, 0));
    CHECK(fixture.game.streetCells().empty());
    CHECK(fixture.ui.street_preview() == nullptr);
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

    REQUIRE(fixture.game.placeStreet(0, 0, 16));

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK_FALSE(fixture.game.hasStreet(0, 0));
    CHECK(fixture.game.streetCells().empty());
    CHECK(fixture.ui.top_is(StateKind::Bulldozing));

    REQUIRE(fixture.game.placeBuilding(
        "house_1", 4, 4, -1, -1, 16, fixture.bus));

    fixture.ui.update(0.0f, click);

    CHECK(fixture.game.buildingPlacements().empty());
}

TEST_CASE("bulldozer drag removes the line between hover cells", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    for (std::int64_t i = 0; i <= 2; ++i) {
        REQUIRE(fixture.game.placeStreet(i, i, 16));
    }
    REQUIRE(fixture.game.placeStreet(1, 0, 16));

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    ScreenInput drag = input_for_cell(fixture, 2.0f, 2.0f);
    drag.confirm_held = true;
    fixture.ui.update(0.0f, drag);

    CHECK_FALSE(fixture.game.hasStreet(0, 0));
    CHECK_FALSE(fixture.game.hasStreet(1, 1));
    CHECK_FALSE(fixture.game.hasStreet(2, 2));
    CHECK(fixture.game.hasStreet(1, 0));
    CHECK(fixture.game.streetCells().size() == 1);
}

TEST_CASE("bulldozer ignores out-of-bounds hover", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeStreet(0, 0, 16));
    fixture.engine.terrain_cells = 7;

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = input_for_cell(fixture, 4.0f, 4.0f);
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    CHECK(fixture.game.hasStreet(0, 0));
    CHECK(fixture.ui.top_is(StateKind::Bulldozing));
}

TEST_CASE("bulldozer Esc exits and keeps changes", "[ui_fsm]")
{
    UiFixture fixture;
    fixture.engine.terrain_cells = 16;

    REQUIRE(fixture.game.placeStreet(0, 0, 16));

    fixture.ui.begin_bulldozer_tool();

    ScreenInput click = center_input();
    click.confirm_clicked = true;
    click.confirm_held = true;
    fixture.ui.update(0.0f, click);

    fixture.ui.cancel();

    CHECK(fixture.ui.top_is(StateKind::Explore));
    CHECK_FALSE(fixture.game.hasStreet(0, 0));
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

    fixture.camera.switch_mode(CameraMode::Free);
    fixture.camera.mouse_look_begin();
    REQUIRE(fixture.camera.looking());

    fixture.ui.begin_bulldozer_tool();
    CHECK(fixture.ui.top_is(StateKind::Explore));

    fixture.camera.mouse_look_end();
    fixture.ui.begin_bulldozer_tool();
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

    fixture.camera.switch_mode(CameraMode::Free);
    fixture.camera.mouse_look_begin();
    REQUIRE(fixture.camera.looking());

    fixture.ui.begin_street_tool();
    CHECK(fixture.ui.top_is(StateKind::Explore));

    fixture.camera.mouse_look_end();
    fixture.ui.begin_street_tool();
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
