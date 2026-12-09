#pragma once

#include <cstdint>
#include <vector>

namespace city {

/// Cells per side.
constexpr int GRID = 32;
/// World size of one cell.
constexpr float CELL = 1.0f;
/// World height of one height step. Keep this out of the data: heights are
/// discrete levels, this is only how tall a level looks. `1.0` with `CELL = 1.0`
/// makes every ramp exactly 45 degrees.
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

/// The `(GRID + 1) x (GRID + 1)` corner heights, layout `corners[cy * (GRID + 1) + cx]`.
std::vector<float> corner_heights(const Terrain& terrain);

/// Height of a grid corner: the midpoint between the *lowest* and the *highest* of
/// the (up to four) cells touching it.
///
/// This one rule is what turns steps into ramps — no ramp tile types, no
/// per-neighbour case analysis.
///
/// Midpoint, not lowest: a corner is shared by up to four cells, so one number has
/// to represent all of them, and picking a side breaks the symmetry. Taking the
/// lowest kept every pit at full depth but flattened every isolated peak to ground
/// level, so a cell raised on its own could be painted as high ground while being
/// drawn flush with its neighbours. The midpoint treats rising and sinking the same
/// way and gives half a level to each, which is why a level change now ramps over
/// two cells instead of one.
/// per-neighbour case analysis, no vertical walls, no gaps and no T-junctions.
///
/// The lowest, knowing it is not neutral: a corner is shared by up to four cells, so
/// one number has to stand for all of them, and whichever side it takes the surface
/// lands half a level away from the stored heights. Taking the lowest puts the ramp on
/// the high side, so a level change renders as a single crisp one-cell 45 degree face
/// with flat ground above and below — that is what makes the map read as terraces. The
/// symmetric alternative (the midpoint of the touching cells) spreads every ramp over
/// two cells; it was tried, and the map stops reading as terraces at all and looks like
/// undifferentiated rolling hills.
///
/// The cost, accepted deliberately: a lone cell one level above its four neighbours has
/// all four of its corners clamped down to them, so it renders flush with the ground
/// instead of as a bump, and raising a single cell in the editor is invisible. A test
/// bounds how many cells that affects; no level change is ever steeper than 45 degrees.
float corner_height(const Terrain& terrain, int cx, int cy);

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
