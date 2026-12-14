#pragma once

#include <optional>

#include "ui/ui_state.h"

class StreetPlacingState : public GroundState {
public:
    explicit StreetPlacingState(UiContext& context);

    StateKind kind() const override { return StateKind::StreetPlacing; }
    void on_update(float dt, const ScreenInput& input) override;
    void on_mouse_look_begin() override;
    void on_cancel() override;
    std::optional<HoverCell> hover() const override;

private:
    std::optional<HoverCell> hover_cell;
    std::optional<HoverCell> last_painted;
};
