#include "ui/states/looking_state.h"

#include "gfx/camera.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"

void LookingState::on_mouse_motion(float dx, float dy)
{
    const float sensitivity = 0.1f;

    ctx.camera.look(-dx * sensitivity, -dy * sensitivity);
}

void LookingState::on_mouse_look_end()
{
    ctx.fsm->pop();
}
