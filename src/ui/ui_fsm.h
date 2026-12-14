#pragma once

#include <optional>

#include "ui/ui_state.h"

struct BuildingDefinition;
struct BuildingPlacement;
struct UiContext;

class UiStateMachine : public StateMachine {
public:
    explicit UiStateMachine(UiContext& context);

    void pop();

    bool top_is(StateKind kind) const;
    bool console_open() const;
    const char* mode_name() const;

    void cancel();
    void mouse_look_begin();
    void mouse_look_end();
    void mouse_moved(float dx, float dy);
    void update(float dt, const ScreenInput& input);

    void toggle_console();
    void begin_placing(const BuildingDefinition* definition);
    void cancel_placing();
    void begin_street_tool();
    void cancel_street_tool();
    void begin_bulldozer_tool();
    void cancel_bulldozer_tool();

    const BuildingDefinition* placing() const;
    std::optional<HoverCell> hover() const;
    const BuildingPlacement* preview() const;

private:
    UiState& active();
    const UiState& active() const;

    UiContext& ctx;
};
