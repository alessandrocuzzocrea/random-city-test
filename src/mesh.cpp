#include "mesh.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

namespace city {
namespace {

uint8_t byte(float c) {
    const float clamped = c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
    return static_cast<uint8_t>(std::lroundf(clamped * 255.0f));
}

/// The four neighbours, in the order the wall loop walks them.
///
/// `shared` is which corner of the cell the shared edge starts at, counting from
/// `corner_world(x, y)` as 0: 0 = (x, y), 1 = (x + 1, y), 2 = (x + 1, y + 1),
/// 3 = (x, y + 1). Walking that edge in the `edge` direction and rising along +Y
/// gives a quad whose winding faces the neighbour, which is what `CULL_CCW` wants.
struct Side {
    int dx;
    int dy;
    int shared;
};

constexpr Side SIDES[4] = {
    {0, -1, 1}, // north: edge runs from (x + 1, y) to (x, y)
    {1, 0, 2},  // east:  edge runs from (x + 1, y + 1) to (x + 1, y)
    {0, 1, 3},  // south: edge runs from (x, y + 1) to (x + 1, y + 1)
    {-1, 0, 0}, // west:  edge runs from (x, y) to (x, y + 1)
};

const float QUAD_UVS[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};

/// Appends one flat-shaded quad: four corners, two triangles, one normal for both.
void add_quad(MeshData& mesh, const glm::vec3 (&corners)[4], const glm::vec3& normal,
              uint32_t color) {
    const auto base = static_cast<uint32_t>(mesh.vertices.size());
    for (int i = 0; i < 4; ++i) {
        Vertex vertex{};
        vertex.x = corners[i].x;
        vertex.y = corners[i].y;
        vertex.z = corners[i].z;
        vertex.nx = normal.x;
        vertex.ny = normal.y;
        vertex.nz = normal.z;
        vertex.u = QUAD_UVS[i][0];
        vertex.v = QUAD_UVS[i][1];
        vertex.abgr = color;
        mesh.vertices.push_back(vertex);
    }
    mesh.indices.insert(mesh.indices.end(),
                        {base, base + 1, base + 2, base, base + 2, base + 3});
}

} // namespace

uint32_t pack_abgr(float r, float g, float b, float a) {
    return static_cast<uint32_t>(byte(a)) << 24 | static_cast<uint32_t>(byte(b)) << 16 |
           static_cast<uint32_t>(byte(g)) << 8 | static_cast<uint32_t>(byte(r));
}

std::vector<GridVertex> build_grid_lines(const Terrain& terrain) {
    const uint32_t color = pack_abgr(0.12f, 0.13f, 0.10f, 0.75f);

    std::vector<GridVertex> lines;
    lines.reserve(static_cast<size_t>(GRID) * (GRID + 1) * 4);

    auto push = [&](int cx, int cy, int level) {
        const XZ world = corner_world(cx, cy);
        lines.push_back({world.x, static_cast<float>(level) * LEVEL + GRID_LIFT, world.z, color});
    };

    // One cell edge at most two cells: draw it once per distinct level. Stacking two
    // identical segments would be drawn twice through the alpha blend and come out
    // darker than its neighbours; a step instead gets a rim on the tall side and a
    // floor line on the short one, which is what makes the terraces read.
    auto edge = [&](int cx0, int cy0, int cx1, int cy1, const int* levels, int count) {
        int lowest = levels[0];
        int highest = levels[0];
        for (int i = 1; i < count; ++i) {
            lowest = std::min(lowest, levels[i]);
            highest = std::max(highest, levels[i]);
        }
        push(cx0, cy0, highest);
        push(cx1, cy1, highest);
        if (lowest != highest) {
            push(cx0, cy0, lowest);
            push(cx1, cy1, lowest);
        }
    };

    // Lines running along X: the edge is shared by the cells above and below it.
    for (int cy = 0; cy <= GRID; ++cy) {
        for (int cx = 0; cx < GRID; ++cx) {
            int levels[2];
            int count = 0;
            if (cy > 0) {
                levels[count++] = terrain.at(cx, cy - 1);
            }
            if (cy < GRID) {
                levels[count++] = terrain.at(cx, cy);
            }
            edge(cx, cy, cx + 1, cy, levels, count);
        }
    }
    // Lines running along Z: shared by the cells to the left and right.
    for (int cx = 0; cx <= GRID; ++cx) {
        for (int cy = 0; cy < GRID; ++cy) {
            int levels[2];
            int count = 0;
            if (cx > 0) {
                levels[count++] = terrain.at(cx - 1, cy);
            }
            if (cx < GRID) {
                levels[count++] = terrain.at(cx, cy);
            }
            edge(cx, cy, cx, cy + 1, levels, count);
        }
    }
    return lines;
}

MeshData build_terrain_mesh(const Terrain& terrain) {
    MeshData mesh;
    // Budget: one top quad per cell, plus one wall quad per lower neighbour. A cell
    // with four lower neighbours is possible, so 4 + 4 quads is the ceiling; the
    // vector only grows when the terrain actually has that many steps.
    const size_t cells = static_cast<size_t>(GRID) * GRID;
    mesh.vertices.reserve(cells * 4);
    mesh.indices.reserve(cells * 6);

    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            const float top = cell_top(terrain, x, y);
            const Rgb rgb = ground_color(terrain.at(x, y));
            const uint32_t color = pack_abgr(rgb.r, rgb.g, rgb.b);

            // The four corners of the cell, walked as one cycle: the far row left to
            // right, then the near row right to left. Get this order wrong and the
            // quad turns into a bowtie — one triangle pointing up, the other down —
            // so half of every cell silently disappears under `CULL_CCW`.
            const XZ c00 = corner_world(x, y);
            const XZ c11 = corner_world(x + 1, y + 1);
            const XZ c10 = corner_world(x + 1, y);
            const XZ c01 = corner_world(x, y + 1);
            const glm::vec3 corners[4] = {{c01.x, top, c01.z},
                                          {c11.x, top, c11.z},
                                          {c10.x, top, c10.z},
                                          {c00.x, top, c00.z}};
            add_quad(mesh, corners, glm::vec3(0.0f, 1.0f, 0.0f), color);

            // One wall per neighbour that sits lower. Only the taller cell emits it,
            // so each step is built once and no two walls ever share a plane.
            for (const Side& side : SIDES) {
                const int nx = x + side.dx;
                const int ny = y + side.dy;
                if (nx < 0 || nx >= GRID || ny < 0 || ny >= GRID) {
                    continue; // the map edge stays open; a skirt is a separate job
                }
                const float neighbourTop = cell_top(terrain, nx, ny);
                if (neighbourTop >= top) {
                    continue;
                }

                // The shared edge, walked in the direction that makes the winding
                // face away from this cell. `(dy, 0, -dx)` is that direction, and
                // cross(edge, +Y) lands on the neighbour, so the wall faces it.
                const XZ shared[4] = {c00, c10, c11, c01};
                const XZ from = shared[side.shared];
                const glm::vec3 along(static_cast<float>(side.dy) * CELL, 0.0f,
                                      static_cast<float>(-side.dx) * CELL);

                const glm::vec3 bottom0(from.x, neighbourTop, from.z);
                const glm::vec3 bottom1 = bottom0 + along;
                const glm::vec3 top1(bottom1.x, top, bottom1.z);
                const glm::vec3 top0(bottom0.x, top, bottom0.z);
                const glm::vec3 wall[4] = {bottom0, bottom1, top1, top0};
                const glm::vec3 facing(static_cast<float>(side.dx), 0.0f,
                                       static_cast<float>(side.dy));
                add_quad(mesh, wall, facing, color);
            }
        }
    }
    return mesh;
}

} // namespace city
