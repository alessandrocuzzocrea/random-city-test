#pragma once

#include "fsm/state_machine.h"
#include "gfx/camera.h"
#include "gfx/camera_mode.h"

struct CameraControlState;
struct ScreenInput;

class CameraController {
public:
    explicit CameraController(float fov_degrees = 60.0f);
    CameraController(const CameraController&) = delete;
    CameraController& operator=(const CameraController&) = delete;

    void update(float dt, const ScreenInput& input);
    void mouse_look_begin();
    void mouse_look_end();
    void mouse_moved(float dx, float dy);
    void switch_mode(CameraMode mode);
    void focus_on(const glm::vec3& target);
    CameraMode mode() const;
    const char* mode_name() const;
    bool looking() const;
    Camera& active();
    const Camera& active() const;

private:
    CameraControlState& active_state();
    const CameraControlState& active_state() const;

    Camera gameplay_camera;
    Camera free_camera;
    float gameplay_distance = 24.0f;
    StateMachine states;
};
