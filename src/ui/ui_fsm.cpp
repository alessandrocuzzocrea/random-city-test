#include "ui/ui_fsm.h"

#include "ui/states/bulldozing_state.h"
#include "ui/states/console_state.h"
#include "ui/states/explore_state.h"
#include "ui/states/looking_state.h"
#include "ui/states/placing_state.h"
#include "ui/states/street_placing_state.h"
#include "ui/ui_context.h"

UiStateMachine::UiStateMachine(UiContext& context) : ctx(context)
{
    ctx.fsm = this;
    push(std::make_unique<ExploreState>(ctx));
}

void UiStateMachine::pop()
{
    if (size() <= 1) {
        return;
    }

    StateMachine::pop();
}

bool UiStateMachine::top_is(StateKind kind) const
{
    return active().kind() == kind;
}

bool UiStateMachine::console_open() const
{
    return top_is(StateKind::Console);
}

const char* UiStateMachine::mode_name() const
{
    switch (active().kind()) {
    case StateKind::Explore:
        return "explore";
    case StateKind::Looking:
        return "looking";
    case StateKind::Placing:
        return "placing";
    case StateKind::Console:
        return "console";
    case StateKind::StreetPlacing:
        return "street";
    case StateKind::Bulldozing:
        return "bulldozer";
    }

    return "explore";
}

void UiStateMachine::cancel()
{
    active().on_cancel();
}

void UiStateMachine::mouse_look_begin()
{
    active().on_mouse_look_begin();
}

void UiStateMachine::mouse_look_end()
{
    active().on_mouse_look_end();
}

void UiStateMachine::mouse_moved(float dx, float dy)
{
    active().on_mouse_motion(dx, dy);
}

void UiStateMachine::update(float dt, const ScreenInput& input)
{
    active().on_update(dt, input);
}

void UiStateMachine::toggle_console()
{
    if (top_is(StateKind::Console)) {
        pop();
        return;
    }

    while (size() > 1 && top_is(StateKind::Looking)) {
        pop();
    }

    push(std::make_unique<ConsoleState>(ctx));
}

void UiStateMachine::begin_placing(const BuildingDefinition* definition)
{
    if (definition == nullptr) {
        return;
    }

    if (top_is(StateKind::Console) || top_is(StateKind::Looking)) {
        return;  // modal rules
    }

    if (top_is(StateKind::Placing) ||
        top_is(StateKind::StreetPlacing) ||
        top_is(StateKind::Bulldozing)) {
        replace_top(std::make_unique<PlacingState>(ctx, definition));
    } else {
        push(std::make_unique<PlacingState>(ctx, definition));
    }
}

void UiStateMachine::cancel_placing()
{
    if (top_is(StateKind::Placing)) {
        pop();
    }
}

void UiStateMachine::begin_street_tool()
{
    if (top_is(StateKind::Console) || top_is(StateKind::Looking)) {
        return;  // modal rules
    }

    if (top_is(StateKind::Placing) ||
        top_is(StateKind::StreetPlacing) ||
        top_is(StateKind::Bulldozing)) {
        replace_top(std::make_unique<StreetPlacingState>(ctx));
    } else {
        push(std::make_unique<StreetPlacingState>(ctx));
    }
}

void UiStateMachine::cancel_street_tool()
{
    if (top_is(StateKind::StreetPlacing)) {
        pop();
    }
}

void UiStateMachine::begin_bulldozer_tool()
{
    if (top_is(StateKind::Console) || top_is(StateKind::Looking)) {
        return;  // modal rules
    }

    if (top_is(StateKind::Placing) ||
        top_is(StateKind::StreetPlacing) ||
        top_is(StateKind::Bulldozing)) {
        replace_top(std::make_unique<BulldozingState>(ctx));
    } else {
        push(std::make_unique<BulldozingState>(ctx));
    }
}

void UiStateMachine::cancel_bulldozer_tool()
{
    if (top_is(StateKind::Bulldozing)) {
        pop();
    }
}

const BuildingDefinition* UiStateMachine::placing() const
{
    return active().placing();
}

std::optional<HoverCell> UiStateMachine::hover() const
{
    return active().hover();
}

const BuildingPlacement* UiStateMachine::preview() const
{
    return active().preview();
}

UiState& UiStateMachine::active()
{
    return static_cast<UiState&>(top());
}

const UiState& UiStateMachine::active() const
{
    return static_cast<const UiState&>(top());
}
