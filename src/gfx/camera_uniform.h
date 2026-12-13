#pragma once

#include <glm/glm.hpp>

// The matrices we send to the vertex shader.
struct CameraUniform {
    glm::mat4 view_projection;
    glm::mat4 model;
};

// The shader expects two 4x4 matrices here.
static_assert(sizeof(CameraUniform) == 128, "CameraUniform must be 128 bytes");
