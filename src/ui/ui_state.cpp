#include "ui/ui_state.h"

#include <cmath>

#include "events/event_bus.h"
#include "events/events.h"
#include "gfx/camera.h"
#include "ui/ui_context.h"

void apply_camera_movement(Camera& camera, const MoveInput& move, float dt)
{
    const float move_speed = 3.0f;

    camera.moveForward(move.forward * move_speed * dt);
    camera.moveRight(move.right * move_speed * dt);
    camera.moveUp(move.up * move_speed * dt);
}

std::optional<HoverCell> compute_hover(
    const UiContext& ctx,
    const ScreenInput& input
)
{
    if (input.mouse_over_ui) {
        return std::nullopt;
    }

    glm::vec3 ground;
    const bool hit = ctx.camera.intersectGroundPlane(
        input.mouse_x,
        input.mouse_y,
        input.display_w,
        input.display_h,
        ground
    );

    if (!hit) {
        return std::nullopt;
    }

    HoverCell cell;
    cell.x = static_cast<std::int64_t>(
        std::floor(ground.x / ctx.cell_size));
    cell.z = static_cast<std::int64_t>(
        std::floor(ground.z / ctx.cell_size));

    return cell;
}

void GroundState::on_update(float dt, const ScreenInput& input)
{
    apply_camera_movement(ctx.camera, input.move, dt);
}

void GroundState::on_space_pressed()
{
    ctx.event_bus.publish(LogMessage{ "test event from spacebar" });
}
