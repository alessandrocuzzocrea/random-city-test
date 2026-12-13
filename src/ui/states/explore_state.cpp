#include "ui/states/explore_state.h"

#include <memory>

#include "ui/states/looking_state.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

void ExploreState::on_update(float dt, const ScreenInput& input)
{
    GroundState::on_update(dt, input);
    hover_cell = compute_hover(ctx, input);
}

void ExploreState::on_mouse_look_begin()
{
    ctx.fsm->push(std::make_unique<LookingState>(ctx));
}

std::optional<HoverCell> ExploreState::hover() const
{
    return hover_cell;
}
