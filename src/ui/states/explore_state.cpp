#include "ui/states/explore_state.h"

#include "ui/ui_context.h"

void ExploreState::on_update(float, const ScreenInput& input)
{
    hover_cell = compute_hover(ctx, input);
}

std::optional<HoverCell> ExploreState::hover() const
{
    return hover_cell;
}
