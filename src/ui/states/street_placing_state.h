#pragma once

#include <optional>

#include "ui/ui_state.h"

class StreetPlacingState : public UiState {
public:
    explicit StreetPlacingState(UiContext& context);

    StateKind kind() const override { return StateKind::StreetPlacing; }
    void on_update(float, const ScreenInput& input) override;
    void on_cancel() override;
    std::optional<HoverCell> hover() const override;
    const StreetPreview* street_preview() const override;

private:
    std::optional<HoverCell> hover_cell;
    std::optional<HoverCell> drag_anchor;
    std::optional<StreetPreview> preview;
};
