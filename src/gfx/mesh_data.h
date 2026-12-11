#pragma once

#include <cstdint>
#include <vector>

#include "gfx/vertex.h"

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};
