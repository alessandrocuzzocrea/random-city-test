#pragma once

#include <optional>
#include <vector>

#include <glm/glm.hpp>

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
    void reset_drag();

    std::optional<HoverCell> hover_cell;
    std::optional<HoverCell> drag_anchor;
    std::optional<HoverCell> drag_last_hover;
    std::optional<StreetPreview> preview;
    std::vector<HoverCell> drag_route;
    std::vector<glm::vec2> drag_pointer_samples;
    glm::vec2 drag_start_ground{ 0.0f, 0.0f };
    bool drag_traced = false;
};
