#pragma once

#include <optional>
#include <vector>

#include <glm/vec3.hpp>

#include "terrain.h"

namespace city {

/// A world-space ray. Same thing Bevy's `Ray3d` was: origin plus a direction that
/// callers are expected to have normalized.
struct Ray {
    glm::vec3 origin;
    glm::vec3 dir;

    glm::vec3 at(float t) const { return origin + dir * t; }
};

struct Cell {
    int x;
    int y;

    bool operator==(const Cell&) const = default;
};

/// Which cell a world position falls in, or `nullopt` if it is off the map.
std::optional<Cell> cell_at(float x, float z);

/// Ground height at a world position, read straight off the corner heights.
///
/// The mesh splits every cell into two triangles along the `(x0, z1)` - `(x1, z0)`
/// diagonal, and this has to split it the same way, or clicking would disagree with
/// what you see. Off the map it returns negative infinity: there is no surface to
/// hit there, and returning an edge height would make rays that pass beside the map
/// "hit" its rim.
float surface_height(const std::vector<float>& corners, float x, float z);

/// Raises (`delta` +1) or lowers (-1) the cell under a ray, clamped to the levels
/// the renderer has colours for. Returns the cell that changed, or `nullopt` if the
/// ray missed the map.
///
/// This is the whole left/right click rule — no window, no mouse — so it can be
/// tested; `main.cpp` only turns SDL events and a cursor into a ray.
std::optional<Cell> terraform_at_ray(Terrain& terrain, const Ray& ray, int delta);

/// Which cell a ray hits: walk it in steps until it goes under the ground, then
/// bisect to find exactly where it crossed.
///
/// Because the ground is a height field, "did the ray hit it" is only a height
/// comparison — no triangle intersection needed.
std::optional<Cell> ray_to_cell(const Ray& ray, const Terrain& terrain);

} // namespace city
