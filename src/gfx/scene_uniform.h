#pragma once

#include <glm/glm.hpp>

struct SceneUniform {
    glm::mat4 view_projection;
    glm::mat4 model;
};

// two mat4 so 128 bytes
static_assert(sizeof(SceneUniform) == 128, "SceneUniform must be 128 bytes");
