#pragma once

#include <glm/glm.hpp>

// The camera matrix we send to the vertex shader.
struct CameraUniform {
    glm::mat4 view_projection;
};

// The shader expects exactly one 4x4 matrix here.
static_assert(sizeof(CameraUniform) == 64, "CameraUniform must be 64 bytes");
