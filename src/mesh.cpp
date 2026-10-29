#include "mesh.h"

#include <cmath>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

namespace city {
namespace {

uint8_t byte(float c) {
    const float clamped = c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
    return static_cast<uint8_t>(std::lroundf(clamped * 255.0f));
}

} // namespace

uint32_t pack_abgr(float r, float g, float b, float a) {
    return static_cast<uint32_t>(byte(a)) << 24 | static_cast<uint32_t>(byte(b)) << 16 |
           static_cast<uint32_t>(byte(g)) << 8 | static_cast<uint32_t>(byte(r));
}

std::vector<GridVertex> build_grid_lines(const Terrain& terrain) {
    const int n = GRID + 1;
    const std::vector<float> corners = corner_heights(terrain);
    const uint32_t color = pack_abgr(0.12f, 0.13f, 0.10f, 0.75f);

    std::vector<GridVertex> lines;
    lines.reserve(static_cast<size_t>(GRID) * (GRID + 1) * 4);

    auto push = [&](int cx, int cy) {
        const XZ world = corner_world(cx, cy);
        lines.push_back({world.x, corners[static_cast<size_t>(cy) * n + cx] + GRID_LIFT, world.z,
                         color});
    };

    // One line per cell edge: first along X, then along Z.
    for (int cy = 0; cy < n; ++cy) {
        for (int cx = 0; cx < GRID; ++cx) {
            push(cx, cy);
            push(cx + 1, cy);
        }
    }
    for (int cx = 0; cx < n; ++cx) {
        for (int cy = 0; cy < GRID; ++cy) {
            push(cx, cy);
            push(cx, cy + 1);
        }
    }
    return lines;
}

MeshData build_terrain_mesh(const Terrain& terrain) {
    const int n = GRID + 1;
    const std::vector<float> corners = corner_heights(terrain);

    MeshData mesh;
    mesh.vertices.reserve(static_cast<size_t>(GRID) * GRID * 4);
    mesh.indices.reserve(static_cast<size_t>(GRID) * GRID * 6);

    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            const XZ w0 = corner_world(x, y);
            const XZ w1 = corner_world(x + 1, y + 1);
            const glm::vec3 a(w0.x, corners[static_cast<size_t>(y) * n + x], w0.z);
            const glm::vec3 b(w1.x, corners[static_cast<size_t>(y) * n + x + 1], w0.z);
            const glm::vec3 c(w0.x, corners[static_cast<size_t>(y + 1) * n + x], w1.z);
            const glm::vec3 d(w1.x, corners[static_cast<size_t>(y + 1) * n + x + 1], w1.z);

            // Counter-clockwise seen from above. Get this backwards and the cell
            // silently disappears instead of erroring.
            const glm::vec3 quad[4] = {c, d, b, a};
            // One normal for both triangles: a tilted quad then shades as a single
            // ramp face instead of two triangles with a crease down the diagonal.
            const glm::vec3 normal =
                glm::normalize(glm::cross(d - c, b - c) + glm::cross(b - c, a - c));

            const Rgb rgb = ground_color(terrain.at(x, y));
            const uint32_t color = pack_abgr(rgb.r, rgb.g, rgb.b);

            const float uvs[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
            const auto base = static_cast<uint32_t>(mesh.vertices.size());
            for (int i = 0; i < 4; ++i) {
                Vertex vertex{};
                vertex.x = quad[i].x;
                vertex.y = quad[i].y;
                vertex.z = quad[i].z;
                vertex.nx = normal.x;
                vertex.ny = normal.y;
                vertex.nz = normal.z;
                vertex.u = uvs[i][0];
                vertex.v = uvs[i][1];
                vertex.abgr = color;
                mesh.vertices.push_back(vertex);
            }
            mesh.indices.insert(mesh.indices.end(),
                                {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }
    return mesh;
}

} // namespace city
