// CPU-only checks for the world pipeline: generation, mesh shape, the click ray and
// the camera maths. No window, no GPU, no shaders, so this runs anywhere CMake does.

#include <cmath>
#include <cstdio>

#include <glm/gtc/type_ptr.hpp>

#include "camera.h"
#include "edit.h"
#include "mesh.h"
#include "terrain.h"

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}

/// A ray straight down onto a cell centre, the path a click takes.
city::Ray down_at(float worldX, float worldZ) {
    return {{worldX, 100.0f, worldZ}, {0.0f, -1.0f, 0.0f}};
}

} // namespace

int main() {
    const city::Terrain terrain = city::Terrain::generate();

    // The generator only produces levels the renderer has colours for.
    bool levels_in_range = true;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const int height = terrain.at(x, y);
            if (height < city::MIN_LEVEL || height > city::MAX_LEVEL) {
                std::printf("  height %d at (%d, %d) outside [%d, %d]\n", height, x, y,
                            city::MIN_LEVEL, city::MAX_LEVEL);
                levels_in_range = false;
            }
        }
    }
    check(levels_in_range, "generator only emits levels the renderer has colours for");

    // A corner is shared by up to four cells, so the rule that picks its height must
    // not care whether a feature sticks up or sinks down. Inverting the terrain has
    // to invert the surface exactly. The first version took the lowest touching cell,
    // which kept every pit at full depth and flattened every isolated peak, so the
    // two shapes came out different.
    city::Terrain inverted;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            inverted.set(x, y, static_cast<int8_t>(-terrain.at(x, y)));
        }
    }
    const std::vector<float> heights = city::corner_heights(terrain);
    const std::vector<float> invertedHeights = city::corner_heights(inverted);
    bool mirrors = true;
    for (size_t i = 0; i < heights.size(); ++i) {
        if (std::fabs(heights[i] + invertedHeights[i]) > 1e-6f) {
            mirrors = false;
        }
    }
    check(mirrors, "inverting the terrain mirrors every corner height");

    // Every cell has to end up on the side of the ground its level says it is on: a
    // MAX_LEVEL cell drawn flush with its neighbours is a cell the player raises and
    // cannot see.
    bool levels_are_visible = true;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const size_t row = static_cast<size_t>(city::GRID + 1);
            const float mean = 0.25f * (heights[static_cast<size_t>(y) * row + x] +
                                        heights[static_cast<size_t>(y) * row + x + 1] +
                                        heights[static_cast<size_t>(y + 1) * row + x] +
                                        heights[static_cast<size_t>(y + 1) * row + x + 1]);
            const int level = terrain.at(x, y);
            if ((level > 0 && !(mean > 0.0f)) || (level < 0 && !(mean < 0.0f))) {
                std::printf("  level %d at (%d, %d) renders at mean height %.2f\n", level, x, y,
                            mean);
                levels_are_visible = false;
            }
        }
    }
    check(levels_are_visible, "a cell always renders on the side of the ground its level says");
    // The corner rule is what makes the terrain read as terraces rather than as rolling
    // hills, so these two numbers are the look. Every ramp has to be one cell wide and
    // rise at most one level: a corner sitting between two cells is what a symmetric
    // rule would give, and it spreads each step over two cells and softens everything.
    const std::vector<float> heights = city::corner_heights(terrain);
    const size_t row = static_cast<size_t>(city::GRID + 1);

    bool ramps_are_one_cell = true;
    size_t flat = 0;
    size_t off_their_level = 0;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const float c[4] = {heights[static_cast<size_t>(y) * row + x],
                                heights[static_cast<size_t>(y) * row + x + 1],
                                heights[static_cast<size_t>(y + 1) * row + x],
                                heights[static_cast<size_t>(y + 1) * row + x + 1]};
            float lowest = c[0];
            float highest = c[0];
            for (const float value : c) {
                lowest = std::min(lowest, value);
                highest = std::max(highest, value);
            }
            if (highest - lowest > city::LEVEL + 1e-4f) {
                std::printf("  cell (%d, %d) spans %.2f levels\n", x, y, highest - lowest);
                ramps_are_one_cell = false;
            }
            if (highest - lowest < 1e-4f) {
                ++flat;
            }
            // The accepted cost of the rule: a lone cell above its four neighbours is
            // clamped down to them, so its own level never appears on its surface. Every
            // other cell is either flat at its level or a ramp with its level on it.
            const float own = static_cast<float>(terrain.at(x, y)) * city::LEVEL;
            bool level_shows = false;
            for (const float value : c) {
                if (std::fabs(value - own) < 1e-4f) {
                    level_shows = true;
                }
            }
            if (!level_shows) {
                ++off_their_level;
            }
        }
    }
    check(ramps_are_one_cell, "every ramp is one cell wide and one level tall");

    // Terraces are the whole look, so most of the map has to actually be flat. At 60%
    // a switch to the symmetric midpoint rule (which lands near 45%) fails here.
    const double flatShare = static_cast<double>(flat) / (city::GRID * city::GRID);
    check(flatShare > 0.6, "most of the map is flat, so the terraces read as terraces");

    // And the known cost stays bounded: a handful of lone peaks render flush with the
    // ground. If this creeps up, the corner rule has started eating real terrain.
    const double offShare = static_cast<double>(off_their_level) / (city::GRID * city::GRID);
    if (offShare > 0.02) {
        std::printf("  %zu cells (%.1f%%) render at a height that is not their level\n",
                    off_their_level, offShare * 100.0);
    }
    check(offShare <= 0.02, "only a bounded handful of cells are clamped off their level");

    // The mesh is one flat-shaded quad per cell: 4 vertices, 2 triangles.
    const city::MeshData mesh = city::build_terrain_mesh(terrain);
    check(mesh.vertices.size() == static_cast<size_t>(city::GRID) * city::GRID * 4,
          "4 vertices per cell");
    check(mesh.indices.size() == static_cast<size_t>(city::GRID) * city::GRID * 6,
          "6 indices per cell");

    // A height field has no overhangs, so every face points at least a little up.
    // Catches a flipped cross product, which would cull the terrain and light it
    // from below instead of erroring.
    bool normals_face_up = true;
    for (const city::Vertex& vertex : mesh.vertices) {
        if (!(vertex.ny > 0.0f)) {
            normals_face_up = false;
        }
    }
    check(normals_face_up, "every terrain normal points up");

    // The grid is one line per cell edge, and every endpoint sits exactly GRID_LIFT
    // above its corner — that lift is the only thing keeping the lines off the
    // triangles, and the corner mapping is the only thing keeping them on the ramps.
    const std::vector<city::GridVertex> grid = city::build_grid_lines(terrain);
    check(grid.size() == 2u * 2u * city::GRID * (city::GRID + 1), "two endpoints per cell edge");

    const std::vector<float> gridCorners = city::corner_heights(terrain);
    bool grid_is_glued = true;
    for (const city::GridVertex& vertex : grid) {
        const float centre = static_cast<float>(city::GRID) / 2.0f;
        const int gx = static_cast<int>(std::lround(vertex.x / city::CELL + centre));
        const int gz = static_cast<int>(std::lround(vertex.z / city::CELL + centre));
        const float expected = gridCorners[static_cast<size_t>(gz) * (city::GRID + 1) + gx] +
                               city::GRID_LIFT;
        if (std::fabs(vertex.y - expected) > 1e-5f) {
            grid_is_glued = false;
        }
    }
    check(grid_is_glued, "every grid vertex sits GRID_LIFT above its corner");

    // A ray straight down onto a cell centre hits that cell — the same path a click
    // takes, so this covers the cell <-> world mapping and the raycast.
    const float half = static_cast<float>(city::GRID) / 2.0f;
    bool every_cell_clickable = true;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const float wx = (static_cast<float>(x) + 0.5f - half) * city::CELL;
            const float wz = (static_cast<float>(y) + 0.5f - half) * city::CELL;
            const std::optional<city::Cell> hit = city::ray_to_cell(down_at(wx, wz), terrain);
            if (!hit.has_value() || hit->x != x || hit->y != y) {
                std::printf("  click ray missed cell (%d, %d)\n", x, y);
                every_cell_clickable = false;
            }
        }
    }
    check(every_cell_clickable, "a downward ray hits every cell centre");

    // Clicking: a ray onto a cell raises it one level, stops at MAX_LEVEL, and a
    // ray that misses changes nothing.
    city::Terrain editable = terrain;
    const city::Cell target{5, 7};
    const float tx = (5.5f - half) * city::CELL;
    const float tz = (7.5f - half) * city::CELL;
    const int startHeight = editable.at(target.x, target.y);

    const std::optional<city::Cell> raised =
        city::terraform_at_ray(editable, down_at(tx, tz), 1);
    check(raised.has_value() && *raised == target, "a click reports the cell it changed");
    check(editable.at(target.x, target.y) ==
              std::clamp(startHeight + 1, city::MIN_LEVEL, city::MAX_LEVEL),
          "a click raises the cell under the cursor");

    for (int i = 0; i < 10; ++i) {
        city::terraform_at_ray(editable, down_at(tx, tz), 1);
    }
    check(editable.at(target.x, target.y) == city::MAX_LEVEL, "clicks clamp at MAX_LEVEL");
    for (int i = 0; i < 10; ++i) {
        city::terraform_at_ray(editable, down_at(tx, tz), -1);
    }
    check(editable.at(target.x, target.y) == city::MIN_LEVEL, "clicks clamp at MIN_LEVEL");

    const city::Terrain before = editable;
    check(!city::terraform_at_ray(editable, down_at(100.0f, 100.0f), 1).has_value(),
          "a click beside the map reports no cell");
    check(editable.heights() == before.heights(), "a click beside the map changes nothing");

    // A ray that goes past the map misses, rather than hitting its rim.
    check(!city::ray_to_cell(down_at(100.0f, 100.0f), terrain).has_value(),
          "a ray beside the map misses");

    // Screen picking: project each cell centre to a pixel, unproject it back to a
    // ray, and the ray has to pass through the point it came from. This is the
    // piece with the most ways to go subtly wrong (y flip, depth range, handedness),
    // and a mistake there is invisible until clicks land in the wrong cell.
    const city::CameraOrbit orbit;
    const glm::vec2 screen(1280.0f, 720.0f);
    const glm::mat4 viewProjection =
        city::orbit_projection(screen.x / screen.y) * city::orbit_view(orbit);
    const std::vector<float> corners = city::corner_heights(terrain);

    bool every_projection_round_trips = true;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const float wx = (static_cast<float>(x) + 0.5f - half) * city::CELL;
            const float wz = (static_cast<float>(y) + 0.5f - half) * city::CELL;
            const glm::vec3 point(wx, city::surface_height(corners, wx, wz), wz);

            const glm::vec4 clip = viewProjection * glm::vec4(point, 1.0f);
            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            const glm::vec2 pixel((ndc.x * 0.5f + 0.5f) * screen.x,
                                  (1.0f - (ndc.y * 0.5f + 0.5f)) * screen.y);

            const city::Ray ray = city::screen_ray(orbit, pixel, screen);
            const glm::vec3 fromOrigin = point - ray.origin;
            const glm::vec3 closest = ray.origin + ray.dir * glm::dot(fromOrigin, ray.dir);
            if (glm::length(point - closest) > 0.01f || glm::dot(fromOrigin, ray.dir) <= 0.0f) {
                std::printf("  screen ray for cell (%d, %d) missed the point it came from\n", x,
                            y);
                every_projection_round_trips = false;
            }
        }
    }
    check(every_projection_round_trips, "projecting a point to a pixel and back gives the same ray");

    // bgfx clips depth to 0..1, so the projection has to be the 0..1 flavour
    // (`_ZO`). Plain `glm::perspective` is -1..1 and would look almost right while
    // quietly clipping anything between 0 and the near plane differently.
    // In view space the camera looks down -Z, so the near plane sits at -NEAR_PLANE.
    const glm::mat4 projection = city::orbit_projection(screen.x / screen.y);
    auto depth_at = [&](float viewZ) {
        const glm::vec4 clip = projection * glm::vec4(0.0f, 0.0f, viewZ, 1.0f);
        return clip.z / clip.w;
    };
    check(std::fabs(depth_at(-city::NEAR_PLANE)) < 1e-4f, "the near plane maps to depth 0");
    check(std::fabs(depth_at(-city::FAR_PLANE) - 1.0f) < 1e-4f,
          "the far plane maps to depth 1");

    // Held movement: one second of "D" swings a known amount, and pitch stops at
    // the clamp instead of tipping the camera under the map.
    city::CameraOrbit moved;
    city::advance_orbit(moved, 1.0f, 0.0f, 1.0f);
    check(std::fabs(moved.yaw - (city::CameraOrbit{}.yaw + city::ORBIT_SPEED)) < 1e-5f,
          "one second of yaw input turns by ORBIT_SPEED");
    city::advance_orbit(moved, 0.0f, 1.0f, 100.0f);
    check(std::fabs(moved.pitch - city::PITCH_MAX) < 1e-5f, "pitch clamps at PITCH_MAX");
    city::advance_orbit(moved, 0.0f, -1.0f, 100.0f);
    check(std::fabs(moved.pitch - city::PITCH_MIN) < 1e-5f, "pitch clamps at PITCH_MIN");
    check(std::fabs(moved.radius - city::CameraOrbit{}.radius) < 1e-5f, "input never moves the camera in");

    // And a click in the middle of the screen lands somewhere on the map.
    const city::Ray centre =
        city::screen_ray(orbit, glm::vec2(screen.x * 0.5f, screen.y * 0.5f), screen);
    check(city::ray_to_cell(centre, terrain).has_value(), "the centre of the screen hits the map");

    if (failures != 0) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all world checks passed (mesh %zu vertices, %zu indices)\n", mesh.vertices.size(),
                mesh.indices.size());
    return 0;
}
