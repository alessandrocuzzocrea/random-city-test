#include "automation/automation_lua.h"

#include <cmath>
#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "automation/automation_context.h"
#include "automation/automation_input.h"
#include "automation/ui_registry.h"
#include "engine_state.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/grid.h"
#include "game/simulation.h"
#include "gfx/camera.h"
#include "gfx/camera_controller.h"
#include "ui/inspector.h"
#include "ui/ui_fsm.h"
#include "ui/ui_state.h"

namespace
{
sol::object nil_object(lua_State* lua_state)
{
    return sol::object(lua_state, sol::nil);
}

bool read_integer_object(
    lua_State* lua_state,
    const sol::object& value,
    lua_Integer& out
)
{
    if (value.get_type() != sol::type::number) {
        return false;
    }

    sol::stack::push(lua_state, value);
    int is_integer = 0;
    const lua_Integer converted =
        lua_tointegerx(lua_state, -1, &is_integer);
    lua_pop(lua_state, 1);

    if (!is_integer) {
        return false;
    }

    out = converted;
    return true;
}

bool parse_button_option(
    const sol::optional<sol::object>& value,
    AutomationMouseButton& button
)
{
    if (!value.has_value()) {
        return parse_automation_button("left", button);
    }

    if (value->get_type() != sol::type::string) {
        return false;
    }

    return parse_automation_button(value->as<std::string>(), button);
}

bool parse_key_option(const sol::object& value, AutomationKey& key)
{
    if (value.get_type() != sol::type::string) {
        return false;
    }

    return parse_automation_key(value.as<std::string>(), key);
}

bool finite_float(double value, float& out)
{
    if (!std::isfinite(value)) {
        return false;
    }

    const float converted = static_cast<float>(value);

    if (!std::isfinite(converted)) {
        return false;
    }

    out = converted;
    return true;
}

bool cell_to_screen(
    const AutomationContext& ctx,
    std::int64_t cell_x,
    std::int64_t cell_z,
    float& out_x,
    float& out_y
)
{
    if (ctx.display_w <= 0.0f || ctx.display_h <= 0.0f
        || ctx.engine_state.terrain_cells == 0) {
        return false;
    }

    const float aspect = ctx.display_w / ctx.display_h;
    const glm::vec3 world = cell_position_to_world(
        static_cast<float>(cell_x) + 0.5f,
        static_cast<float>(cell_z) + 0.5f,
        ctx.engine_state.terrain_cells
    );
    const glm::mat4 view_projection =
        ctx.camera.active().viewProjection(aspect);
    const glm::vec4 clip =
        view_projection * glm::vec4(world.x, world.y, world.z, 1.0f);

    if (clip.w <= 0.0f) {
        return false;
    }

    const float ndc_x = clip.x / clip.w;
    const float ndc_y = clip.y / clip.w;
    const float screen_x = (ndc_x * 0.5f + 0.5f) * ctx.display_w;
    const float screen_y =
        (1.0f - (ndc_y * 0.5f + 0.5f)) * ctx.display_h;

    if (screen_x < 0.0f || screen_x > ctx.display_w
        || screen_y < 0.0f || screen_y > ctx.display_h) {
        return false;
    }

    out_x = screen_x;
    out_y = screen_y;
    return true;
}

const char* selection_kind_name(SelectionKind kind)
{
    switch (kind) {
    case SelectionKind::None:
        return "none";
    case SelectionKind::Agent:
        return "agent";
    case SelectionKind::Building:
        return "building";
    case SelectionKind::Terrain:
        return "terrain";
    }

    return "none";
}
}

void register_automation_lua(sol::state& lua, AutomationContext& ctx)
{
    lua_State* const lua_state = lua.lua_state();

    sol::table automation = lua.create_named_table("automation");

    automation.set_function(
        "state",
        [&lua, &ctx]() {
            sol::table result = lua.create_table();

            result["frame"] = static_cast<lua_Integer>(ctx.frame);
            result["display_w"] = ctx.display_w;
            result["display_h"] = ctx.display_h;
            result["mode"] = ctx.ui.mode_name();
            result["console_open"] = ctx.ui.console_open();

            const BuildingDefinition* placing = ctx.ui.placing();
            if (placing != nullptr) {
                result["placing"] = placing->name;
            } else {
                result["placing"] = sol::nil;
            }

            const std::optional<HoverCell> hover = ctx.ui.hover();
            if (hover.has_value()) {
                sol::table hover_table = lua.create_table();
                hover_table["x"] = static_cast<lua_Integer>(hover->x);
                hover_table["z"] = static_cast<lua_Integer>(hover->z);
                result["hover"] = hover_table;
            } else {
                result["hover"] = sol::nil;
            }

            const BuildingPlacement* preview = ctx.ui.preview();
            if (preview != nullptr) {
                sol::table preview_table = lua.create_table();
                preview_table["name"] = preview->name;
                preview_table["cell_x"] =
                    static_cast<lua_Integer>(preview->cell_x);
                preview_table["cell_z"] =
                    static_cast<lua_Integer>(preview->cell_z);
                preview_table["width_m"] = preview->width_m;
                preview_table["depth_m"] = preview->depth_m;
                result["preview"] = preview_table;
            } else {
                result["preview"] = sol::nil;
            }

            result["inspector_open"] = ctx.inspector.is_open();

            const Selection& selection = ctx.inspector.current_selection();
            sol::table selection_table = lua.create_table();
            selection_table["kind"] = selection_kind_name(selection.kind);
            selection_table["index"] =
                static_cast<lua_Integer>(selection.index);
            selection_table["cell_x"] =
                static_cast<lua_Integer>(selection.cell_x);
            selection_table["cell_z"] =
                static_cast<lua_Integer>(selection.cell_z);
            result["selection"] = selection_table;

            result["terrain_cells"] = ctx.engine_state.terrain_cells;
            result["visualize_depth"] = ctx.engine_state.visualize_depth;
            result["visualize_pollution"] =
                ctx.engine_state.visualize_pollution;

            result["paused"] = ctx.simulation.paused();
            result["speed_index"] = ctx.simulation.speed_index();
            result["game_minutes"] =
                static_cast<lua_Integer>(ctx.simulation.game_minutes());

            const GameClock clock = ctx.simulation.clock();
            sol::table clock_table = lua.create_table();
            clock_table["year"] = clock.year;
            clock_table["month"] = clock.month;
            clock_table["day"] = clock.day;
            clock_table["hour"] = clock.hour;
            clock_table["minute"] = clock.minute;
            result["clock"] = clock_table;

            if (ctx.game_state.hasResource(kCurrencyResource)) {
                result["currency"] = static_cast<lua_Integer>(
                    ctx.game_state.resourceAmount(kCurrencyResource));
            } else {
                result["currency"] = sol::nil;
            }

            result["building_count"] = static_cast<lua_Integer>(
                ctx.game_state.buildingPlacements().size());
            result["agent_count"] = static_cast<lua_Integer>(
                ctx.game_state.agents().size());
            result["pollution_version"] = static_cast<lua_Integer>(
                ctx.game_state.terrainPollutionVersion());

            return result;
        }
    );

    automation.set_function(
        "pollution",
        [&ctx, lua_state](lua_Integer x, lua_Integer z) -> sol::object {
            const std::uint32_t cells = ctx.engine_state.terrain_cells;
            if (cells == 0) {
                return nil_object(lua_state);
            }

            const std::vector<TerrainCellData>& data =
                ctx.game_state.terrainCellData();
            if (data.empty()) {
                return nil_object(lua_state);
            }

            const std::int64_t first = min_cell_index(cells);
            const std::int64_t end = end_cell_index(cells);
            const std::int64_t cell_x = static_cast<std::int64_t>(x);
            const std::int64_t cell_z = static_cast<std::int64_t>(z);

            if (cell_x < first || cell_x >= end
                || cell_z < first || cell_z >= end) {
                return nil_object(lua_state);
            }

            const std::uint64_t index =
                static_cast<std::uint64_t>(cell_x - first)
                + static_cast<std::uint64_t>(cell_z - first)
                    * static_cast<std::uint64_t>(cells);

            if (index >= static_cast<std::uint64_t>(data.size())) {
                return nil_object(lua_state);
            }

            return sol::make_object(lua_state, data[index].pollution);
        }
    );

    automation.set_function(
        "cellToScreen",
        [&lua, &ctx, lua_state](
            lua_Integer cell_x,
            lua_Integer cell_z
        ) -> sol::object {
            float screen_x = 0.0f;
            float screen_y = 0.0f;
            const bool visible = cell_to_screen(
                ctx,
                static_cast<std::int64_t>(cell_x),
                static_cast<std::int64_t>(cell_z),
                screen_x,
                screen_y
            );

            if (!visible) {
                return nil_object(lua_state);
            }

            sol::table result = lua.create_table();
            result["x"] = screen_x;
            result["y"] = screen_y;
            return sol::object(result);
        }
    );

    automation.set_function(
        "item",
        [&lua, &ctx, lua_state](const std::string& label) -> sol::object {
            const UiItemRecord* item = ctx.ui_registry.find(label);
            if (item == nullptr) {
                return nil_object(lua_state);
            }

            sol::table result = lua.create_table();
            result["x"] = item->x;
            result["y"] = item->y;
            result["w"] = item->width;
            result["h"] = item->height;
            result["checked"] = item->checked;
            result["enabled"] = item->enabled;
            return sol::object(result);
        }
    );

    automation.set_function(
        "clickLabel",
        [&ctx](const std::string& label) -> bool {
            const UiItemRecord* item = ctx.ui_registry.find(label);
            if (item == nullptr || !item->enabled) {
                return false;
            }

            ctx.input.click(
                item->x + item->width * 0.5f,
                item->y + item->height * 0.5f,
                AutomationMouseButton::Left,
                ctx.frame
            );
            return true;
        }
    );

    automation.set_function(
        "beginPlacing",
        [&ctx](const std::string& name) -> bool {
            const BuildingDefinition* definition =
                ctx.definitions.find(name);
            if (definition == nullptr) {
                return false;
            }

            ctx.ui.begin_placing(definition);
            return ctx.ui.placing() == definition;
        }
    );

    automation.set_function(
        "beginStreetTool",
        [&ctx]() -> bool {
            ctx.ui.begin_street_tool();
            return ctx.ui.top_is(StateKind::StreetPlacing);
        }
    );

    automation.set_function(
        "beginBulldozer",
        [&ctx]() -> bool {
            ctx.ui.begin_bulldozer_tool();
            return ctx.ui.top_is(StateKind::Bulldozing);
        }
    );

    automation.set_function(
        "cancel",
        [&ctx]() {
            ctx.ui.cancel();
        }
    );

    automation.set_function(
        "toggleConsole",
        [&ctx]() -> bool {
            ctx.ui.toggle_console();
            return ctx.ui.console_open();
        }
    );

    automation.set_function(
        "setSpeed",
        [&ctx, lua_state](sol::object index) -> bool {
            lua_Integer speed = 0;
            if (!read_integer_object(lua_state, index, speed)) {
                return false;
            }

            if (speed < 0 || speed >= Simulation::SPEED_COUNT) {
                return false;
            }

            ctx.simulation.set_speed(static_cast<int>(speed));
            return true;
        }
    );

    automation.set_function(
        "togglePause",
        [&ctx]() -> bool {
            ctx.simulation.toggle_pause();
            return ctx.simulation.paused();
        }
    );

    automation.set_function(
        "selectBuildingAt",
        [&ctx](lua_Integer cell_x, lua_Integer cell_z) -> bool {
            const HoverCell cell{
                static_cast<std::int64_t>(cell_x),
                static_cast<std::int64_t>(cell_z)
            };
            const std::optional<std::size_t> found = find_building_at(
                ctx.game_state.buildingPlacements(),
                ctx.definitions,
                cell
            );

            if (!found.has_value()) {
                return false;
            }

            ctx.inspector.select(Selection{
                SelectionKind::Building,
                *found,
                0,
                0
            });
            return true;
        }
    );

    automation.set_function(
        "closeInspector",
        [&ctx]() {
            ctx.inspector.close();
        }
    );

    automation.set_function(
        "mouseMove",
        [&ctx](double x, double y) -> bool {
            float screen_x = 0.0f;
            float screen_y = 0.0f;
            if (!finite_float(x, screen_x) || !finite_float(y, screen_y)) {
                return false;
            }

            ctx.input.move_to(screen_x, screen_y, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "mouseDown",
        [&ctx](sol::optional<sol::object> button) -> bool {
            AutomationMouseButton parsed = AutomationMouseButton::Left;
            if (!parse_button_option(button, parsed)) {
                return false;
            }

            ctx.input.button_down(parsed, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "mouseUp",
        [&ctx](sol::optional<sol::object> button) -> bool {
            AutomationMouseButton parsed = AutomationMouseButton::Left;
            if (!parse_button_option(button, parsed)) {
                return false;
            }

            ctx.input.button_up(parsed, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "click",
        [&ctx](
            double x,
            double y,
            sol::optional<sol::object> button
        ) -> bool {
            float screen_x = 0.0f;
            float screen_y = 0.0f;
            if (!finite_float(x, screen_x) || !finite_float(y, screen_y)) {
                return false;
            }

            AutomationMouseButton parsed = AutomationMouseButton::Left;
            if (!parse_button_option(button, parsed)) {
                return false;
            }

            ctx.input.click(screen_x, screen_y, parsed, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "clickCell",
        [&ctx](
            lua_Integer cell_x,
            lua_Integer cell_z,
            sol::optional<sol::object> button
        ) -> bool {
            AutomationMouseButton parsed = AutomationMouseButton::Left;
            if (!parse_button_option(button, parsed)) {
                return false;
            }

            float screen_x = 0.0f;
            float screen_y = 0.0f;
            if (!cell_to_screen(
                    ctx,
                    static_cast<std::int64_t>(cell_x),
                    static_cast<std::int64_t>(cell_z),
                    screen_x,
                    screen_y)) {
                return false;
            }

            ctx.input.click(screen_x, screen_y, parsed, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "key",
        [&ctx](sol::object name) -> bool {
            AutomationKey parsed = AutomationKey::Escape;
            if (!parse_key_option(name, parsed)) {
                return false;
            }

            ctx.input.key_tap(parsed, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "keyDown",
        [&ctx](sol::object name) -> bool {
            AutomationKey parsed = AutomationKey::Escape;
            if (!parse_key_option(name, parsed)) {
                return false;
            }

            ctx.input.key_down(parsed, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "keyUp",
        [&ctx](sol::object name) -> bool {
            AutomationKey parsed = AutomationKey::Escape;
            if (!parse_key_option(name, parsed)) {
                return false;
            }

            ctx.input.key_up(parsed, ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "type",
        [&ctx](sol::object text) -> bool {
            if (text.get_type() != sol::type::string) {
                return false;
            }

            ctx.input.type_text(text.as<std::string>(), ctx.frame);
            return true;
        }
    );

    automation.set_function(
        "screenshot",
        [&ctx](sol::object path) -> bool {
            if (path.get_type() != sol::type::string) {
                return false;
            }

            const std::string value = path.as<std::string>();
            if (value.empty() || ctx.screenshot_requested) {
                return false;
            }

            ctx.screenshot_requested = true;
            ctx.screenshot_path = value;
            ctx.screenshot_finished = false;
            ctx.screenshot_ok = false;
            ctx.screenshot_width = 0;
            ctx.screenshot_height = 0;
            ctx.screenshot_error.clear();
            return true;
        }
    );
}
