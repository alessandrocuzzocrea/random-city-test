#include "gfx/camera.h"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

const float NEAR_PLANE = 0.1f;
const float FAR_PLANE = 1000.0f;
const float MAX_PITCH = 89.0f;

Camera::Camera(
    const glm::vec3& position,
    const glm::vec3& target,
    float fov_degrees
)
{
    this->position = position;
    this->fov_degrees = fov_degrees;

    glm::vec3 direction = glm::normalize(target - position);
    pitch = glm::degrees(asin(direction.y));
    yaw = glm::degrees(atan2(-direction.x, -direction.z));
}

Camera::Camera(
    const glm::vec3& focus,
    float yaw_degrees,
    float pitch_degrees,
    float distance,
    float fov_degrees
)
{
    yaw = yaw_degrees;
    pitch = pitch_degrees;
    this->fov_degrees = fov_degrees;
    position = focus - getForward() * distance;
}

void Camera::look(float yaw_delta, float pitch_delta)
{
    yaw = yaw + yaw_delta;

    while (yaw > 180.0f) {
        yaw = yaw - 360.0f;
    }
    while (yaw < -180.0f) {
        yaw = yaw + 360.0f;
    }

    pitch = pitch + pitch_delta;
    if (pitch > MAX_PITCH) {
        pitch = MAX_PITCH;
    }
    if (pitch < -MAX_PITCH) {
        pitch = -MAX_PITCH;
    }
}

void Camera::moveForward(float distance)
{
    position = position + getForward() * distance;
}

void Camera::moveGroundForward(float distance)
{
    glm::vec3 direction = getForward();
    direction.y = 0.0f;

    if (glm::length(direction) < 0.000001f) {
        return;
    }

    direction = glm::normalize(direction);
    position = position + direction * distance;
}

void Camera::moveRight(float distance)
{
    position = position + getRight() * distance;
}

void Camera::moveUp(float distance)
{
    position.y = position.y + distance;
}

void Camera::focus_on(const glm::vec3& target)
{
    const glm::vec3 forward = getForward();

    if (forward.y < -0.000001f)
    {
        const float t = -position.y / forward.y;
        const glm::vec3 focus = position + forward * t;
        glm::vec3 delta = target - focus;
        delta.y = 0.0f;
        position = position + delta;
        return;
    }

    const glm::vec3 to_target_raw = target - position;
    if (glm::length(to_target_raw) < 0.000001f)
    {
        return;
    }

    const glm::vec3 to_target = glm::normalize(to_target_raw);
    pitch = std::clamp(
        glm::degrees(std::asin(std::clamp(to_target.y, -1.0f, 1.0f))),
        -MAX_PITCH,
        MAX_PITCH
    );
    yaw = glm::degrees(std::atan2(-to_target.x, -to_target.z));
}

glm::mat4 Camera::viewProjection(float aspect) const
{
    if (aspect <= 0.0f) {
        aspect = 1.0f;
    }

    glm::vec3 up(0.0f, 1.0f, 0.0f);
    glm::mat4 view = glm::lookAtRH(position, position + getForward(), up);

    glm::mat4 projection = glm::perspectiveRH_ZO(
        glm::radians(fov_degrees),
        aspect,
        NEAR_PLANE,
        FAR_PLANE
    );

    return projection * view;
}

bool Camera::screenRay(
    float screen_x,
    float screen_y,
    float screen_width,
    float screen_height,
    glm::vec3& origin,
    glm::vec3& direction
) const
{
    if (screen_width <= 0.0f || screen_height <= 0.0f) {
        return false;
    }

    float aspect = screen_width / screen_height;
    float ndc_x = (2.0f * screen_x / screen_width) - 1.0f;
    float ndc_y = 1.0f - (2.0f * screen_y / screen_height);

    glm::mat4 inverse_view_projection = glm::inverse(viewProjection(aspect));

    glm::vec4 near_point = inverse_view_projection
        * glm::vec4(ndc_x, ndc_y, 0.0f, 1.0f);

    if (near_point.w == 0.0f) {
        return false;
    }

    glm::vec3 near_world = glm::vec3(near_point) / near_point.w;
    glm::vec3 ray = near_world - position;
    const float length = glm::length(ray);

    if (length < 0.000001f) {
        return false;
    }

    origin = position;
    direction = ray / length;
    return true;
}

bool Camera::intersectGroundPlane(
    float screen_x,
    float screen_y,
    float screen_width,
    float screen_height,
    glm::vec3& ground
) const
{
    glm::vec3 origin;
    glm::vec3 direction;

    if (!screenRay(
            screen_x,
            screen_y,
            screen_width,
            screen_height,
            origin,
            direction))
    {
        return false;
    }

    if (std::abs(direction.y) < 0.000001f) {
        return false;
    }

    float t = -origin.y / direction.y;
    if (t < 0.0f) {
        return false;
    }

    ground = origin + direction * t;
    ground.y = 0.0f;
    return true;
}

glm::vec3 Camera::getForward() const
{
    float yaw_radians = glm::radians(yaw);
    float pitch_radians = glm::radians(pitch);
    float cos_pitch = cos(pitch_radians);

    return glm::vec3(
        -sin(yaw_radians) * cos_pitch,
        sin(pitch_radians),
        -cos(yaw_radians) * cos_pitch
    );
}

glm::vec3 Camera::getRight() const
{
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    return glm::normalize(glm::cross(getForward(), up));
}
