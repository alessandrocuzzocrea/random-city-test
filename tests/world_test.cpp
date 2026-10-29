// CPU-only checks for the world pipeline: generation, mesh shape, the click ray and
// the camera maths. No window, no GPU, no shaders, so this runs anywhere CMake does.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <tuple>

#include <glm/geometric.hpp>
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

    // Every cell is a flat slab at its own level, and every step is a vertical wall
    // built by the taller of the two cells. Nothing is shared and nothing is
    // interpolated, so the geometry has to agree with the height map exactly — that
    // is the whole point of giving up the shared-corner ramps.
    const city::MeshData mesh = city::build_terrain_mesh(terrain);

    size_t steps = 0;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const int level = terrain.at(x, y);
            if (x + 1 < city::GRID && terrain.at(x + 1, y) < level) {
                ++steps;
            }
            if (y + 1 < city::GRID && terrain.at(x, y + 1) < level) {
                ++steps;
            }
            if (x > 0 && terrain.at(x - 1, y) < level) {
                ++steps;
            }
            if (y > 0 && terrain.at(x, y - 1) < level) {
                ++steps;
            }
        }
    }
    const size_t cells = static_cast<size_t>(city::GRID) * city::GRID;
    check(mesh.vertices.size() == (cells + steps) * 4,
          "one top quad per cell, one wall quad per step, four vertices each");
    check(mesh.indices.size() == (cells + steps) * 6, "six indices per quad");

    // Winding has to match the declared normal on every triangle, tops and walls
    // alike. A wall built the wrong way round is silently culled, so it reads as a
    // hole in the terrace instead of failing.
    bool winding_matches = true;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const city::Vertex& a = mesh.vertices[mesh.indices[i]];
        const city::Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const city::Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const glm::vec3 first(b.x - a.x, b.y - a.y, b.z - a.z);
        const glm::vec3 second(c.x - a.x, c.y - a.y, c.z - a.z);
        const glm::vec3 declared(a.nx, a.ny, a.nz);
        if (glm::dot(glm::cross(first, second), declared) <= 0.0f) {
            winding_matches = false;
        }
    }
    check(winding_matches, "every triangle winds the way its normal points");

    // Tops face up, walls face sideways, and a wall spans exactly from the short
    // cell's top up to its own: that is what makes it the taller cell's wall. Measured
    // from the quad centroid, because a wall *corner* sits on a corner of the grid,
    // where stepping off the face lands you in the cell next door along the edge.
    bool faces_are_unit_length = true;
    bool walls_face_shorter_ground = true;
    for (const city::Vertex& vertex : mesh.vertices) {
        if (std::fabs(glm::length(glm::vec3(vertex.nx, vertex.ny, vertex.nz)) - 1.0f) > 1e-4f) {
            faces_are_unit_length = false;
        }
    }
    check(faces_are_unit_length, "every face has a unit normal");

    for (size_t quad = 0; quad + 3 < mesh.vertices.size(); quad += 4) {
        const city::Vertex& first = mesh.vertices[quad];
        if (first.ny > 0.0f) {
            continue; // a top face
        }
        float centreX = 0.0f;
        float centreZ = 0.0f;
        float lowest = mesh.vertices[quad].y;
        float highest = mesh.vertices[quad].y;
        for (size_t v = quad; v < quad + 4; ++v) {
            centreX += mesh.vertices[v].x;
            centreZ += mesh.vertices[v].z;
            lowest = std::min(lowest, mesh.vertices[v].y);
            highest = std::max(highest, mesh.vertices[v].y);
        }
        centreX *= 0.25f;
        centreZ *= 0.25f;

        const float offset = 0.5f * city::CELL;
        const std::optional<city::Cell> behind =
            city::cell_at(centreX - first.nx * offset, centreZ - first.nz * offset);
        const std::optional<city::Cell> beyond =
            city::cell_at(centreX + first.nx * offset, centreZ + first.nz * offset);
        if (!behind.has_value() || !beyond.has_value()) {
            walls_face_shorter_ground = false;
            continue;
        }
        const float ownTop = city::cell_top(terrain, behind->x, behind->y);
        const float otherTop = city::cell_top(terrain, beyond->x, beyond->y);
        if (!(otherTop < ownTop) || std::fabs(highest - ownTop) > 1e-4f ||
            std::fabs(lowest - otherTop) > 1e-4f) {
            walls_face_shorter_ground = false;
        }
    }
    check(walls_face_shorter_ground, "every wall faces the shorter ground it steps down to");

    // And every cell's four top corners exist at exactly its own level: no half
    // levels, no interpolation, nothing rounded.
    std::set<std::tuple<int, int, int>> positions;
    for (const city::Vertex& vertex : mesh.vertices) {
        positions.emplace(static_cast<int>(std::lround(vertex.x * 1000.0f)),
                          static_cast<int>(std::lround(vertex.y * 1000.0f)),
                          static_cast<int>(std::lround(vertex.z * 1000.0f)));
    }
    bool tops_at_their_level = true;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const float top = city::cell_top(terrain, x, y);
            const int cornerX[4] = {x, x + 1, x + 1, x};
            const int cornerZ[4] = {y, y, y + 1, y + 1};
            for (int i = 0; i < 4; ++i) {
                const city::XZ world = city::corner_world(cornerX[i], cornerZ[i]);
                if (positions.count({static_cast<int>(std::lround(world.x * 1000.0f)),
                                     static_cast<int>(std::lround(top * 1000.0f)),
                                     static_cast<int>(std::lround(world.z * 1000.0f))}) == 0) {
                    std::printf("  cell (%d, %d) has no top corner at level %.2f\n", x, y, top);
                    tops_at_their_level = false;
                }
            }
        }
    }
    check(tops_at_their_level, "every cell's top quad sits at exactly its own level");

    // The grid is one segment per cell edge, plus a second segment on the same edge
    // wherever the two cells disagree about height: a rim on the tall side and a
    // floor line on the short one.
    size_t edges = 0;
    size_t stepEdges = 0;
    for (int cy = 0; cy <= city::GRID; ++cy) {
        for (int cx = 0; cx < city::GRID; ++cx) {
            ++edges;
            if (cy > 0 && cy < city::GRID && terrain.at(cx, cy - 1) != terrain.at(cx, cy)) {
                ++stepEdges;
            }
        }
    }
    for (int cx = 0; cx <= city::GRID; ++cx) {
        for (int cy = 0; cy < city::GRID; ++cy) {
            ++edges;
            if (cx > 0 && cx < city::GRID && terrain.at(cx - 1, cy) != terrain.at(cx, cy)) {
                ++stepEdges;
            }
        }
    }
    const std::vector<city::GridVertex> grid = city::build_grid_lines(terrain);
    check(grid.size() == 2u * (edges + stepEdges), "one segment per edge, two per step");

    // Every endpoint sits GRID_LIFT above a cell that touches that corner, so a line
    // is drawn on a top rather than floating in the gap over a wall.
    bool grid_is_glued = true;
    for (const city::GridVertex& vertex : grid) {
        const float centre = static_cast<float>(city::GRID) / 2.0f;
        const int gx = static_cast<int>(std::lround(vertex.x / city::CELL + centre));
        const int gz = static_cast<int>(std::lround(vertex.z / city::CELL + centre));
        bool found = false;
        for (int dy = -1; dy <= 0; ++dy) {
            for (int dx = -1; dx <= 0; ++dx) {
                const int x = gx + dx;
                const int y = gz + dy;
                if (x < 0 || x >= city::GRID || y < 0 || y >= city::GRID) {
                    continue;
                }
                if (std::fabs(vertex.y - (city::cell_top(terrain, x, y) + city::GRID_LIFT)) <
                    1e-5f) {
                    found = true;
                }
            }
        }
        if (!found) {
            grid_is_glued = false;
        }
    }
    check(grid_is_glued, "every grid vertex sits GRID_LIFT above a cell it touches");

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

    bool every_projection_round_trips = true;
    for (int y = 0; y < city::GRID; ++y) {
        for (int x = 0; x < city::GRID; ++x) {
            const float wx = (static_cast<float>(x) + 0.5f - half) * city::CELL;
            const float wz = (static_cast<float>(y) + 0.5f - half) * city::CELL;
            const glm::vec3 point(wx, city::surface_height(terrain, wx, wz), wz);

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
