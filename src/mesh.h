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

/// Turns the height map into one continuous surface: a flat-shaded quad per cell,
/// sharing its corners with the neighbours.
///
/// Because the corners are shared, the surface has no walls, no gaps and no
/// T-junctions, and a level change comes out as a ramp without anyone asking for
/// one. 1024 cells become 4096 vertices and 2048 triangles.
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
/// corner, so each line climbs ramps with the mesh instead of floating over them.
///
/// The Bevy version rebuilt this every frame because `Gizmos` is immediate mode.
/// Nothing changes unless the terrain does, so this is built on demand instead.
std::vector<GridVertex> build_grid_lines(const Terrain& terrain);

/// Packs 0..1 colour components into the ABGR word bgfx's `a_color0` expects.
uint32_t pack_abgr(float r, float g, float b, float a = 1.0f);

} // namespace city
