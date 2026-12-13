#pragma once

#include "ui/ui_state.h"

class ConsoleState : public UiState {
public:
    explicit ConsoleState(UiContext& context) : UiState(context) {}

    StateKind kind() const override { return StateKind::Console; }
};
