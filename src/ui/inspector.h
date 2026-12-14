#pragma once

#include "ui/ui_state.h"

class BuildingDefinitions;
class GameState;
struct EngineState;

class InspectorPanel {
public:
    void select(const Selection& next_selection);
    void close();
    bool is_open() const;
    const Selection& current_selection() const;
    void draw(
        const GameState& game_state,
        const BuildingDefinitions& definitions,
        const EngineState& engine_state
    );

private:
    Selection selection;
    bool open = false;
    float animation = 0.0f;
};
