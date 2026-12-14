#pragma once

#include <optional>

#include "ui/ui_state.h"

class BulldozingState : public UiState {
public:
    explicit BulldozingState(UiContext& context);

    StateKind kind() const override { return StateKind::Bulldozing; }
    void on_update(float, const ScreenInput& input) override;
    void on_cancel() override;
    std::optional<HoverCell> hover() const override;

private:
    std::optional<HoverCell> hover_cell;
    std::optional<HoverCell> last_bulldozed;
};
