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

static constexpr float kTraceDeviationCells = 0.30f;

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

static float distance_to_line(
    const glm::vec2& point,
    const glm::vec2& start,
    const glm::vec2& end
)
{
    const float dx = end.x - start.x;
    const float dz = end.y - start.y;
    const float length = std::sqrt(dx * dx + dz * dz);

    if (length < 0.0001f) {
        const float px = point.x - start.x;
        const float pz = point.y - start.y;
        return std::sqrt(px * px + pz * pz);
    }

    const float cross =
        dx * (point.y - start.y) - dz * (point.x - start.x);
    return std::fabs(cross) / length;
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
            drag_pointer_samples.clear();
            drag_traced = false;

            if (const std::optional<glm::vec2> ground =
                    pointer_ground(ctx, input))
            {
                drag_start_ground = *ground;
                drag_pointer_samples.push_back(*ground);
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
            drag_pointer_samples.push_back(*ground);

            if (!drag_traced) {
                for (const glm::vec2& sample : drag_pointer_samples) {
                    if (distance_to_line(
                            sample,
                            drag_start_ground,
                            *ground) > kTraceDeviationCells)
                    {
                        drag_traced = true;
                        break;
                    }
                }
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
    drag_pointer_samples.clear();
    drag_start_ground = glm::vec2(0.0f, 0.0f);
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
