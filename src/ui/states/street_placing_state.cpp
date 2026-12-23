#include "ui/states/street_placing_state.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "engine_state.h"
#include "game/grid.h"
#include "gfx/camera.h"
#include "gfx/camera_controller.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

// Pointer movement is grouped into segments; a clear direction change
// switches the drag from the clean L route to the traced stair-step route.
static constexpr float kTraceSegmentCells = 0.40f;
static constexpr float kTraceTurnCos = 0.78f; // about 39 degrees

static bool street_cell_in_bounds(
    const HoverCell& cell,
    std::uint32_t terrain_cells
)
{
    const std::int64_t first_cell = min_cell_index(terrain_cells);
    const std::int64_t last_cell = end_cell_index(terrain_cells);

    return cell.x >= first_cell && cell.z >= first_cell
        && cell.x < last_cell && cell.z < last_cell;
}

static std::int64_t abs_difference(std::int64_t a, std::int64_t b)
{
    return a >= b ? a - b : b - a;
}

static std::optional<glm::vec2> pointer_ground(
    const UiContext& ctx,
    const ScreenInput& input
)
{
    if (input.mouse_over_ui || ctx.cameras.looking()) {
        return std::nullopt;
    }

    glm::vec3 ground;
    if (!ctx.cameras.active().intersectGroundPlane(
            input.mouse_x,
            input.mouse_y,
            input.display_w,
            input.display_h,
            ground))
    {
        return std::nullopt;
    }

    return glm::vec2(ground.x, ground.z);
}

static bool route_contains(
    const std::vector<HoverCell>& cells,
    const HoverCell& cell
)
{
    for (const HoverCell& existing : cells) {
        if (existing.x == cell.x && existing.z == cell.z) {
            return true;
        }
    }

    return false;
}

static std::vector<HoverCell> build_route(
    const HoverCell& anchor,
    const HoverCell& endpoint
)
{
    std::vector<HoverCell> cells;
    const std::int64_t abs_dx =
        abs_difference(endpoint.x, anchor.x);
    const std::int64_t abs_dz =
        abs_difference(endpoint.z, anchor.z);

    if (abs_dx == 0 && abs_dz == 0) {
        cells.push_back(anchor);
        return cells;
    }

    if (abs_dx >= abs_dz) {
        const std::int64_t step_x = endpoint.x >= anchor.x ? 1 : -1;
        std::int64_t x = anchor.x;

        while (true) {
            cells.push_back(HoverCell{ x, anchor.z });
            if (x == endpoint.x) {
                break;
            }
            x += step_x;
        }

        if (anchor.z != endpoint.z) {
            const std::int64_t step_z = endpoint.z > anchor.z ? 1 : -1;
            std::int64_t z = anchor.z + step_z;

            while (true) {
                cells.push_back(HoverCell{ endpoint.x, z });
                if (z == endpoint.z) {
                    break;
                }
                z += step_z;
            }
        }

        return cells;
    }

    const std::int64_t step_z = endpoint.z >= anchor.z ? 1 : -1;
    std::int64_t z = anchor.z;

    while (true) {
        cells.push_back(HoverCell{ anchor.x, z });
        if (z == endpoint.z) {
            break;
        }
        z += step_z;
    }

    if (anchor.x != endpoint.x) {
        const std::int64_t step_x = endpoint.x > anchor.x ? 1 : -1;
        std::int64_t x = anchor.x + step_x;

        while (true) {
            cells.push_back(HoverCell{ x, endpoint.z });
            if (x == endpoint.x) {
                break;
            }
            x += step_x;
        }
    }

    return cells;
}

StreetPlacingState::StreetPlacingState(UiContext& context)
    : UiState(context)
{
}

void StreetPlacingState::on_update(float, const ScreenInput& input)
{
    hover_cell = compute_hover(ctx, input);
    const std::uint32_t terrain_cells = ctx.engine_state.terrain_cells;

    if (!drag_anchor) {
        preview.reset();

        if (input.confirm_clicked &&
            hover_cell &&
            terrain_cells > 0 &&
            street_cell_in_bounds(*hover_cell, terrain_cells) &&
            ctx.game_state.canPlaceStreet(
                hover_cell->x,
                hover_cell->z,
                terrain_cells))
        {
            drag_anchor = hover_cell;
            drag_last_hover = hover_cell;
            drag_route.clear();
            drag_route.push_back(*hover_cell);
            drag_has_segment = false;
            drag_last_segment = glm::vec2(0.0f, 0.0f);
            drag_traced = false;

            if (const std::optional<glm::vec2> ground =
                    pointer_ground(ctx, input))
            {
                drag_turn_anchor = *ground;
            }

            StreetPreview one_cell;
            one_cell.cells = drag_route;
            one_cell.valid = true;
            preview = std::move(one_cell);
        }

        return;
    }

    if (terrain_cells > 0 && hover_cell) {
        const std::int64_t first_cell = min_cell_index(terrain_cells);
        const std::int64_t last_cell = end_cell_index(terrain_cells);

        HoverCell endpoint = *hover_cell;
        if (endpoint.x < first_cell) {
            endpoint.x = first_cell;
        }
        if (endpoint.x >= last_cell) {
            endpoint.x = last_cell - 1;
        }
        if (endpoint.z < first_cell) {
            endpoint.z = first_cell;
        }
        if (endpoint.z >= last_cell) {
            endpoint.z = last_cell - 1;
        }

        if (const std::optional<glm::vec2> ground =
                pointer_ground(ctx, input))
        {
            const glm::vec2 delta = *ground - drag_turn_anchor;
            const float length = std::sqrt(
                delta.x * delta.x + delta.y * delta.y);

            if (length >= kTraceSegmentCells) {
                if (drag_has_segment && !drag_traced) {
                    const float previous_length = std::sqrt(
                        drag_last_segment.x * drag_last_segment.x
                        + drag_last_segment.y * drag_last_segment.y);
                    const float dot =
                        drag_last_segment.x * delta.x
                        + drag_last_segment.y * delta.y;
                    const float denominator = previous_length * length;

                    if (denominator > 0.0001f &&
                        dot / denominator < kTraceTurnCos)
                    {
                        drag_traced = true;
                    }
                }

                drag_last_segment = delta;
                drag_has_segment = true;
                drag_turn_anchor = *ground;
            }
        }

        if (drag_last_hover &&
            (drag_last_hover->x != endpoint.x ||
             drag_last_hover->z != endpoint.z))
        {
            const std::vector<HoverCell> connector =
                build_route(*drag_last_hover, endpoint);

            for (std::size_t i = 1; i < connector.size(); ++i) {
                if (!route_contains(drag_route, connector[i])) {
                    drag_route.push_back(connector[i]);
                }
            }

            drag_last_hover = endpoint;
        }

        StreetPreview next;

        if (drag_traced) {
            next.cells = drag_route;
        } else {
            next.cells = build_route(*drag_anchor, endpoint);
        }

        next.valid = true;

        for (const HoverCell& cell : next.cells) {
            if (!ctx.game_state.canPlaceStreet(
                    cell.x,
                    cell.z,
                    terrain_cells))
            {
                next.valid = false;
                break;
            }
        }

        preview = std::move(next);
    } else {
        preview.reset();
    }

    if (input.confirm_released) {
        if (hover_cell && preview && preview->valid) {
            for (const HoverCell& cell : preview->cells) {
                ctx.game_state.placeStreet(
                    cell.x,
                    cell.z,
                    terrain_cells
                );
            }
        }

        reset_drag();
        return;
    }

    if (!input.confirm_held) {
        reset_drag();
    }
}

void StreetPlacingState::on_cancel()
{
    if (drag_anchor) {
        reset_drag();
        return;
    }

    preview.reset();
    ctx.fsm->pop();
}

void StreetPlacingState::reset_drag()
{
    drag_anchor.reset();
    drag_last_hover.reset();
    drag_route.clear();
    drag_turn_anchor = glm::vec2(0.0f, 0.0f);
    drag_last_segment = glm::vec2(0.0f, 0.0f);
    drag_has_segment = false;
    drag_traced = false;
    preview.reset();
}

std::optional<HoverCell> StreetPlacingState::hover() const
{
    return hover_cell;
}

const StreetPreview* StreetPlacingState::street_preview() const
{
    return preview ? &*preview : nullptr;
}
