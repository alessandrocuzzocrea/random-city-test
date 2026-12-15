#pragma once

struct Vertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
    float r = 0.8f, g = 0.3f, b = 0.2f;
};

static_assert(sizeof(Vertex) == 44);
