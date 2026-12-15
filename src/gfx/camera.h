#pragma once

#include <glm/glm.hpp>

class Camera {
public:
    Camera(
        const glm::vec3& position,
        const glm::vec3& target,
        float fov_degrees = 60.0f
    );
    Camera(
        const glm::vec3& focus,
        float yaw_degrees,
        float pitch_degrees,
        float distance,
        float fov_degrees = 60.0f
    );

    void look(float yaw_delta, float pitch_delta);
    void moveForward(float distance);
    void moveGroundForward(float distance);
    void moveRight(float distance);
    void moveUp(float distance);
    void focus_on(const glm::vec3& target);

    glm::mat4 viewProjection(float aspect) const;

    bool screenRay(
        float screen_x,
        float screen_y,
        float screen_width,
        float screen_height,
        glm::vec3& origin,
        glm::vec3& direction
    ) const;

    bool intersectGroundPlane(
        float screen_x,
        float screen_y,
        float screen_width,
        float screen_height,
        glm::vec3& ground
    ) const;

private:
    glm::vec3 getForward() const;
    glm::vec3 getRight() const;

    glm::vec3 position;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float fov_degrees = 60.0f;
};
