#pragma once

struct Vertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
};

static_assert(sizeof(Vertex) == 32);
