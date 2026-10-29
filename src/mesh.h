#pragma once

#include <cstdint>
#include <vector>

#include "terrain.h"

namespace city {

/// One vertex in bgfx's layout. Field order and types matter: this struct *is* the
/// vertex declaration, so it must stay in sync with `vertex_layout()` in the
/// renderer (position, normal, uv, packed colour — all tight floats except the
/// colour, which bgfx wants as 4 normalized bytes).
struct Vertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
    uint32_t abgr;
};

static_assert(sizeof(Vertex) == 36, "bgfx vertex layout expects a tight 36-byte struct");

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

/// Turns the height map into terraces: one flat-shaded quad per cell at that cell's
/// own level, plus one vertical wall quad wherever a neighbour sits lower.
///
/// Nothing is shared between cells, so a cell always renders at exactly the level it
/// stores — no ramps, no half-levels, no colour that disagrees with the shape. The
/// cost is that steps have real vertical faces, and the wall count follows the
/// terrain: roughly 1024 top quads plus one wall per step edge.
///
/// Only the taller of two cells emits the wall, which is why no two walls ever land
/// on the same plane. The map edge stays open — a skirt around the border is a
/// separate job.
MeshData build_terrain_mesh(const Terrain& terrain);

/// A grid line vertex: position and colour. The grid is drawn as a line list, so it
/// has its own, smaller layout than the terrain.
struct GridVertex {
    float x, y, z;
    uint32_t abgr;
};

/// How far the grid sits above the surface, or the lines and the triangles z-fight.
constexpr float GRID_LIFT = 0.02f;

/// The tile grid over the ground, as a line list: two vertices per line, corner to
/// corner, drawn on the flat tops so each cell is outlined at its own height. A step
/// gets two segments on the same edge — one on the rim, one on the floor below it.
///
/// The Bevy version rebuilt this every frame because `Gizmos` is immediate mode.
/// Nothing changes unless the terrain does, so this is built on demand instead.
std::vector<GridVertex> build_grid_lines(const Terrain& terrain);

/// Packs 0..1 colour components into the ABGR word bgfx's `a_color0` expects.
uint32_t pack_abgr(float r, float g, float b, float a = 1.0f);

} // namespace city
