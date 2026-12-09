#include "camera.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

namespace city {
namespace {

/// The map centre; every orbit looks at it.
const glm::vec3 TARGET(0.0f, 0.0f, 0.0f);

} // namespace

void advance_orbit(CameraOrbit& orbit, float yawAxis, float pitchAxis, float dt) {
    orbit.yaw += yawAxis * ORBIT_SPEED * dt;
    orbit.pitch = glm::clamp(orbit.pitch + pitchAxis * ORBIT_SPEED * dt, PITCH_MIN, PITCH_MAX);
}

glm::vec3 orbit_position(const CameraOrbit& orbit) {
    // Bevy's `Quat::from_euler(EulerRot::YXZ, yaw, pitch, 0)`: yaw about Y, then
    // pitch about X. Spelled out as two axis-angle products instead of guessing at
    // euler-order helpers, which differ between libraries.
    const glm::quat rotation = glm::angleAxis(orbit.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
                               glm::angleAxis(orbit.pitch, glm::vec3(1.0f, 0.0f, 0.0f));
    return rotation * glm::vec3(0.0f, 0.0f, orbit.radius);
}

glm::mat4 orbit_view(const CameraOrbit& orbit) {
    return glm::lookAt(orbit_position(orbit), TARGET, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 orbit_projection(float aspect) {
    return glm::perspectiveRH_ZO(FOV_Y, aspect, NEAR_PLANE, FAR_PLANE);
}

Ray screen_ray(const CameraOrbit& orbit, glm::vec2 pixel, glm::vec2 size) {
    const glm::mat4 inverseViewProjection =
        glm::inverse(orbit_projection(size.x / size.y) * orbit_view(orbit));

    // Pixels are top-left origin with y down; clip space is bottom-left with y up.
    const float ndcX = 2.0f * pixel.x / size.x - 1.0f;
    const float ndcY = 1.0f - 2.0f * pixel.y / size.y;

    glm::vec4 nearPoint = inverseViewProjection * glm::vec4(ndcX, ndcY, 0.0f, 1.0f);
    glm::vec4 farPoint = inverseViewProjection * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
    nearPoint /= nearPoint.w;
    farPoint /= farPoint.w;

    const glm::vec3 origin(nearPoint);
    return {origin, glm::normalize(glm::vec3(farPoint - nearPoint))};
}

} // namespace city
