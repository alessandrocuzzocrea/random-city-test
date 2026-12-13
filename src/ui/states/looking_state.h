#pragma once

#include "ui/ui_state.h"

class LookingState : public GroundState {
public:
    explicit LookingState(UiContext& context) : GroundState(context) {}

    StateKind kind() const override { return StateKind::Looking; }
    void on_mouse_motion(float dx, float dy) override;
    void on_mouse_look_end() override;
};
