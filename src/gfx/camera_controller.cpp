#include "gfx/camera_controller.h"

#include <algorithm>
#include <memory>

#include "gfx/camera_mode.h"
#include "ui/screen_input.h"

struct CameraControlState : State {
    virtual CameraMode mode() const = 0;
    virtual Camera& camera() = 0;
    virtual const Camera& camera() const = 0;
    virtual void on_update(float dt, const ScreenInput& input) = 0;
    virtual void on_mouse_look_begin() {}
    virtual void on_mouse_look_end() {}
    virtual void on_mouse_motion(float, float) {}
    virtual bool looking() const { return false; }
};

struct GameplayCameraState : CameraControlState {
    GameplayCameraState(Camera& camera_ref, float& distance_ref)
        : camera_ref(camera_ref), distance_ref(distance_ref)
    {
    }

    CameraMode mode() const override { return CameraMode::Gameplay; }
    Camera& camera() override { return camera_ref; }
    const Camera& camera() const override { return camera_ref; }

    void on_update(float dt, const ScreenInput& input) override
    {
        const float pan_speed = 0.8f * distance_ref;
        camera_ref.moveGroundForward(input.move.forward * pan_speed * dt);
        camera_ref.moveRight(input.move.right * pan_speed * dt);

        if (!input.mouse_over_ui && input.zoom != 0.0f) {
            const float new_distance = std::clamp(
                distance_ref - input.zoom * 2.0f,
                6.0f,
                120.0f
            );
            camera_ref.moveForward(distance_ref - new_distance);
            distance_ref = new_distance;
        }
    }

    Camera& camera_ref;
    float& distance_ref;
};

struct FreeCameraState : CameraControlState {
    explicit FreeCameraState(Camera& camera_ref) : camera_ref(camera_ref) {}

    CameraMode mode() const override { return CameraMode::Free; }
    Camera& camera() override { return camera_ref; }
    const Camera& camera() const override { return camera_ref; }

    void on_update(float dt, const ScreenInput& input) override
    {
        const float move_speed = 3.0f;
        camera_ref.moveForward(input.move.forward * move_speed * dt);
        camera_ref.moveRight(input.move.right * move_speed * dt);
        camera_ref.moveUp(input.move.up * move_speed * dt);
    }

    void on_mouse_look_begin() override
    {
        looking_active = true;
    }

    void on_mouse_look_end() override
    {
        looking_active = false;
    }

    void on_mouse_motion(float dx, float dy) override
    {
        if (!looking_active) {
            return;
        }

        camera_ref.look(-dx * 0.1f, -dy * 0.1f);
    }

    bool looking() const override { return looking_active; }

    Camera& camera_ref;
    bool looking_active = false;
};

CameraController::CameraController(float fov_degrees)
    : gameplay_camera(
          glm::vec3(0.0f, 0.0f, 0.0f),
          45.0f,
          -45.0f,
          24.0f,
          fov_degrees
      ),
      free_camera(
          glm::vec3(20.0f, 14.0f, 20.0f),
          glm::vec3(0.0f, 0.0f, 0.0f),
          fov_degrees
      ),
      gameplay_distance(24.0f)
{
    states.push(std::make_unique<GameplayCameraState>(
        gameplay_camera,
        gameplay_distance
    ));
}

void CameraController::update(float dt, const ScreenInput& input)
{
    active_state().on_update(dt, input);
}

void CameraController::mouse_look_begin()
{
    active_state().on_mouse_look_begin();
}

void CameraController::mouse_look_end()
{
    active_state().on_mouse_look_end();
}

void CameraController::mouse_moved(float dx, float dy)
{
    active_state().on_mouse_motion(dx, dy);
}

void CameraController::switch_mode(CameraMode mode)
{
    if (active_state().mode() == mode) {
        return;
    }

    if (mode == CameraMode::Gameplay) {
        states.replace_top(std::make_unique<GameplayCameraState>(
            gameplay_camera,
            gameplay_distance
        ));
    } else {
        states.replace_top(std::make_unique<FreeCameraState>(free_camera));
    }
}

void CameraController::focus_on(const glm::vec3& target)
{
    active().focus_on(target);
}

CameraMode CameraController::mode() const
{
    return active_state().mode();
}

const char* CameraController::mode_name() const
{
    if (mode() == CameraMode::Gameplay) {
        return "gameplay";
    }

    return "free";
}

bool CameraController::looking() const
{
    return active_state().looking();
}

Camera& CameraController::active()
{
    return active_state().camera();
}

const Camera& CameraController::active() const
{
    return active_state().camera();
}

CameraControlState& CameraController::active_state()
{
    return static_cast<CameraControlState&>(states.top());
}

const CameraControlState& CameraController::active_state() const
{
    return static_cast<const CameraControlState&>(states.top());
}
