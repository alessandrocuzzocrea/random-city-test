#pragma once

#include "ui/move_input.h"

struct ScreenInput {
    MoveInput move;
    float mouse_x = 0.0f;
    float mouse_y = 0.0f;
    float display_w = 0.0f;
    float display_h = 0.0f;
    bool mouse_over_ui = false;
    bool confirm_clicked = false;
    bool confirm_released = false;
    bool confirm_held = false;
    float zoom = 0.0f;
};
