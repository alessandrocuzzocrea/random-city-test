#pragma once

#include <optional>

#include "ui/ui_state.h"

class ExploreState : public UiState {
public:
    explicit ExploreState(UiContext& context) : UiState(context) {}

    StateKind kind() const override { return StateKind::Explore; }
    void on_update(float, const ScreenInput& input) override;
    std::optional<HoverCell> hover() const override;

private:
    std::optional<HoverCell> hover_cell;
};
