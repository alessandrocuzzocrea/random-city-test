#pragma once

#include <optional>

#include "game/game_state.h"
#include "ui/ui_state.h"

struct BuildingDefinition;

class PlacingState : public UiState {
public:
    PlacingState(UiContext& context, const BuildingDefinition* building_definition);

    StateKind kind() const override { return StateKind::Placing; }
    void on_update(float, const ScreenInput& input) override;
    void on_cancel() override;
    std::optional<HoverCell> hover() const override;
    const BuildingPlacement* preview() const override;
    const BuildingDefinition* placing() const override;

private:
    const BuildingDefinition* definition;
    std::optional<HoverCell> hover_cell;
    BuildingPlacement preview_placement;
    bool preview_valid = false;
};
