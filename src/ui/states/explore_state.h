#pragma once

#include <optional>

#include "ui/ui_state.h"

class ExploreState : public GroundState {
public:
    explicit ExploreState(UiContext& context) : GroundState(context) {}

    StateKind kind() const override { return StateKind::Explore; }
    void on_update(float dt, const ScreenInput& input) override;
    void on_mouse_look_begin() override;
    std::optional<HoverCell> hover() const override;

private:
    std::optional<HoverCell> hover_cell;
};
