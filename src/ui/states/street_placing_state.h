#pragma once

#include <optional>

#include "ui/ui_state.h"

enum class StreetAxisLock { None, XFirst, ZFirst, DiagonalFirst };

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
    StreetAxisLock axis_lock = StreetAxisLock::None;
    std::optional<StreetPreview> preview;
};
