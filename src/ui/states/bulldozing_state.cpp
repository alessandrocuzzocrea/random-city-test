#include "ui/states/bulldozing_state.h"

#include <cstdint>
#include <memory>

#include "engine_state.h"
#include "ui/states/looking_state.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

static bool bulldoze_cell_in_bounds(
    const HoverCell& cell,
    std::uint32_t terrain_cells
)
{
    const std::int64_t limit = static_cast<std::int64_t>(terrain_cells);

    return cell.x >= 0 && cell.z >= 0 && cell.x < limit && cell.z < limit;
}

static void bulldoze_cell(UiContext& ctx, const HoverCell& cell)
{
    ctx.game_state.removeStreet(cell.x, cell.z);
    ctx.game_state.removeBuildingAt(cell.x, cell.z);
}

static void bulldoze_line(
    UiContext& ctx,
    const HoverCell& from,
    const HoverCell& to
)
{
    std::int64_t x = from.x;
    std::int64_t z = from.z;

    std::int64_t dx = to.x - from.x;
    if (dx < 0) {
        dx = -dx;
    }

    std::int64_t dz = to.z - from.z;
    if (dz < 0) {
        dz = -dz;
    }

    dz = -dz;

    const std::int64_t step_x = from.x < to.x ? 1 : -1;
    const std::int64_t step_z = from.z < to.z ? 1 : -1;
    std::int64_t error = dx + dz;

    while (true) {
        HoverCell cell;
        cell.x = x;
        cell.z = z;
        bulldoze_cell(ctx, cell);

        if (x == to.x && z == to.z) {
            break;
        }

        const std::int64_t doubled = 2 * error;

        if (doubled >= dz) {
            error += dz;
            x += step_x;
        }

        if (doubled <= dx) {
            error += dx;
            z += step_z;
        }
    }
}

BulldozingState::BulldozingState(UiContext& context)
    : GroundState(context)
{
}

void BulldozingState::on_update(float dt, const ScreenInput& input)
{
    GroundState::on_update(dt, input);
    hover_cell = compute_hover(ctx, input);

    if (!hover_cell ||
        !bulldoze_cell_in_bounds(
            *hover_cell, ctx.engine_state.terrain_cells) ||
        !input.confirm_held) {
        last_bulldozed.reset();
        return;
    }

    if (input.confirm_clicked) {
        bulldoze_cell(ctx, *hover_cell);
        last_bulldozed = hover_cell;
        return;
    }

    if (last_bulldozed) {
        bulldoze_line(ctx, *last_bulldozed, *hover_cell);
        last_bulldozed = hover_cell;
    }
}

void BulldozingState::on_mouse_look_begin()
{
    ctx.fsm->push(std::make_unique<LookingState>(ctx));
}

void BulldozingState::on_cancel()
{
    ctx.fsm->pop();
}

std::optional<HoverCell> BulldozingState::hover() const
{
    return hover_cell;
}
