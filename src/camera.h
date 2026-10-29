#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "edit.h"

namespace city {

/// Orbit state: the camera always looks at the middle of the map from `radius`
/// away. Yaw and pitch are what WASD changes.
struct CameraOrbit {
    float yaw = -0.7f;
    float pitch = -0.5f;
    float radius = 52.0f;
};

/// Radians per second.
constexpr float ORBIT_SPEED = 1.2f;

/// Pitch stays negative: the camera sits above the target looking down at it. The
/// clamp keeps it clear of straight-down and straight-sideways, where the framing
/// has no good answer and the ground fills the screen.
constexpr float PITCH_MIN = -1.2f;
constexpr float PITCH_MAX = -0.2f;

/// Bevy's `Camera3d` default: 45 degrees, vertical.
constexpr float FOV_Y = 0.7853981633974483f; // pi / 4

/// Clip planes. The orbit camera is always about `radius` units out and the map is
/// 32 x 32, so nothing is ever closer than ~25 units: a tight range buys depth
/// precision that Bevy's 0.1 / 1000 defaults spend for nothing.
constexpr float NEAR_PLANE = 1.0f;
constexpr float FAR_PLANE = 200.0f;

/// Moves an orbit state by `dt` seconds of held input.
///
/// The axes are -1/0/+1 rather than keys so the movement rules — speed, direction,
/// and the pitch clamp — can be tested without a window. `main` is what reads SDL.
void advance_orbit(CameraOrbit& orbit, float yawAxis, float pitchAxis, float dt);

/// Where the camera sits for a given orbit state.
glm::vec3 orbit_position(const CameraOrbit& orbit);

/// Camera transform for an orbit state. One function so the setup and the
/// per-frame update can never disagree.
glm::mat4 orbit_view(const CameraOrbit& orbit);

/// Right-handed, depth 0..1 (`_ZO`). bgfx normalizes clip-space depth to 0..1 like
/// D3D and Vulkan, so plain `glm::perspective` (-1..1) would be wrong here.
glm::mat4 orbit_projection(float aspect);

/// World ray through a screen pixel, `(0, 0)` being the top-left corner.
///
/// This is the piece Bevy's `viewport_to_world` did: push the pixel through the
/// inverse view-projection at both depth ends and connect the dots.
Ray screen_ray(const CameraOrbit& orbit, glm::vec2 pixel, glm::vec2 size);

} // namespace city
