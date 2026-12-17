#include "ui/states/placing_state.h"

#include <cstdint>

#include "engine_state.h"
#include "game/building_definitions.h"
#include "game/grid.h"
#include "gfx/camera_controller.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

PlacingState::PlacingState(
    UiContext& context,
    const BuildingDefinition* building_definition
)
    : UiState(context), definition(building_definition)
{
}

void PlacingState::on_update(float, const ScreenInput& input)
{
    hover_cell = std::nullopt;
    preview_valid = false;

    if (ctx.cameras.looking()) {
        return;
    }

    hover_cell = compute_hover(ctx, input);

    if (!hover_cell) {
        return;
    }

    const std::int64_t first_cell =
        min_cell_index(ctx.engine_state.terrain_cells);
    const std::int64_t last_cell =
        end_cell_index(ctx.engine_state.terrain_cells);

    const std::int64_t placement_x =
        hover_cell->x - static_cast<std::int64_t>(definition->width_m / 2);
    const std::int64_t placement_z =
        hover_cell->z - static_cast<std::int64_t>(definition->depth_m / 2);

    const bool fits =
        placement_x >= first_cell &&
        placement_z >= first_cell &&
        placement_x <= last_cell - definition->width_m &&
        placement_z <= last_cell - definition->depth_m;

    if (fits) {
        preview_placement.name = definition->name;
        preview_placement.cell_x = placement_x;
        preview_placement.cell_z = placement_z;
        preview_placement.width_m = definition->width_m;
        preview_placement.depth_m = definition->depth_m;
        preview_valid = true;
    }

    if (input.confirm_clicked) {
        ctx.game_state.placeBuilding(
            definition->name,
            definition->width_m,
            definition->depth_m,
            placement_x,
            placement_z,
            ctx.engine_state.terrain_cells,
            ctx.event_bus
        );
    }
}

void PlacingState::on_cancel()
{
    ctx.fsm->pop();
}

std::optional<HoverCell> PlacingState::hover() const
{
    return hover_cell;
}

const BuildingPlacement* PlacingState::preview() const
{
    return preview_valid ? &preview_placement : nullptr;
}

const BuildingDefinition* PlacingState::placing() const
{
    return definition;
}
