#pragma once

#include <cstdint>
#include <vector>

namespace city {

/// Cells per side.
constexpr int GRID = 32;
/// World size of one cell.
constexpr float CELL = 1.0f;
/// World height of one height step. Keep this out of the data: heights are
/// discrete levels, this is only how tall a level looks. It is also the height of
/// the wall between two cells one level apart, so `1.0` with `CELL = 1.0` makes
/// every terrace edge exactly as tall as a cell is wide.
constexpr float LEVEL = 1.0f;

/// The levels the world has for now. Widening these is the "more than three
/// levels" job: the mesh does not care, but `ground_color` would need a colour
/// per level.
constexpr int MIN_LEVEL = -1;
constexpr int MAX_LEVEL = 1;

/// Deterministic pseudo-random value in `0..1` for an integer lattice point.
///
/// A hash, not a random source: the same cell always gets the same number, so the
/// terrain is identical on every run without storing a seed anywhere.
float hash01(int x, int y);

/// Bilinear value noise: hashed lattice corners, faded with a smoothstep so the
/// hills come out rounded instead of blocky.
float value_noise(float x, float y);

/// The map: one level per cell, stored flat as `heights[y * GRID + x]`.
class Terrain {
public:
    /// Two octaves of hashed value noise squeezed into three levels.
    static Terrain generate();

    int8_t at(int x, int y) const { return heights_[y * GRID + x]; }
    void set(int x, int y, int8_t height) { heights_[y * GRID + x] = height; }

    const std::vector<int8_t>& heights() const { return heights_; }

private:
    std::vector<int8_t> heights_ = std::vector<int8_t>(GRID * GRID, 0);
};

/// World Y of the flat top of a cell, in world units.
///
/// Every cell is a flat slab at its own level — no shared corner heights, so no
/// interpolation and no ramps. A level change is a vertical wall, emitted by the
/// higher of the two cells.
float cell_top(const Terrain& terrain, int x, int y);

struct XZ {
    float x;
    float z;
};

/// World X/Z of a grid *corner* (not a cell centre).
XZ corner_world(int cx, int cy);

struct Rgb {
    float r;
    float g;
    float b;
};

/// Ground colour by height level: dirt down low, grass in the middle, dry sand up
/// top. Deliberately cheap — a real terrain would blend by slope instead.
Rgb ground_color(int level);

} // namespace city
