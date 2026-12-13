#pragma once

#include "ui/ui_state.h"

class BuildingDefinitions;
class GameState;

void draw_hover_label(
    const HoverCell& cell,
    const GameState& game_state,
    const BuildingDefinitions& definitions
);
