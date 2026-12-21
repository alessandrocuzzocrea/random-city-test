#include "ui/states/street_placing_state.h"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "engine_state.h"
#include "game/grid.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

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

    if (abs_dx == abs_dz) {
        const std::int64_t step_x = endpoint.x >= anchor.x ? 1 : -1;
        const std::int64_t step_z = endpoint.z >= anchor.z ? 1 : -1;
        HoverCell current = anchor;
        cells.push_back(current);

        for (std::int64_t i = 0; i < abs_dx; ++i) {
            current.x += step_x;
            current.z += step_z;
            cells.push_back(current);
        }

        return cells;
    }

    if (abs_dx > abs_dz) {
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

            StreetPreview one_cell;
            one_cell.cells.push_back(*hover_cell);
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

        StreetPreview next;
        next.cells = build_route(*drag_anchor, endpoint);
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
            const std::vector<HoverCell>& cells = preview->cells;

            if (!cells.empty()) {
                ctx.game_state.placeStreet(
                    cells[0].x,
                    cells[0].z,
                    terrain_cells
                );

                for (std::size_t i = 1; i < cells.size(); ++i) {
                    ctx.game_state.placeStreetSegment(
                        cells[i - 1].x,
                        cells[i - 1].z,
                        cells[i].x,
                        cells[i].z,
                        terrain_cells
                    );
                }
            }
        }

        drag_anchor.reset();
        preview.reset();
        return;
    }

    if (!input.confirm_held) {
        drag_anchor.reset();
        preview.reset();
    }
}

void StreetPlacingState::on_cancel()
{
    if (drag_anchor) {
        drag_anchor.reset();
        preview.reset();
        return;
    }

    preview.reset();
    ctx.fsm->pop();
}

std::optional<HoverCell> StreetPlacingState::hover() const
{
    return hover_cell;
}

const StreetPreview* StreetPlacingState::street_preview() const
{
    return preview ? &*preview : nullptr;
}
