#include "edit.h"

#include <algorithm>
#include <limits>

namespace city {

std::optional<Cell> cell_at(float x, float z) {
    const float half = static_cast<float>(GRID) / 2.0f;
    const float gx = x / CELL + half;
    const float gz = z / CELL + half;
    if (gx < 0.0f || gz < 0.0f || gx >= static_cast<float>(GRID) || gz >= static_cast<float>(GRID)) {
        return std::nullopt;
    }
    return Cell{static_cast<int>(gx), static_cast<int>(gz)};
}

float surface_height(const Terrain& terrain, float x, float z) {
    // The ground is flat per cell, so this is a lookup rather than an
    // interpolation — the same number the mesher puts on that cell's top quad.
    const std::optional<Cell> cell = cell_at(x, z);
    if (!cell.has_value()) {
        // Off the map there is no surface to hit. Returning an edge height here
        // instead would make rays that pass beside the map "hit" its rim.
        return -std::numeric_limits<float>::infinity();
    }
    return cell_top(terrain, cell->x, cell->y);
}

std::optional<Cell> terraform_at_ray(Terrain& terrain, const Ray& ray, int delta) {
    const std::optional<Cell> cell = ray_to_cell(ray, terrain);
    if (!cell.has_value()) {
        return std::nullopt;
    }
    const int height = std::clamp(static_cast<int>(terrain.at(cell->x, cell->y)) + delta, MIN_LEVEL,
                                  MAX_LEVEL);
    terrain.set(cell->x, cell->y, static_cast<int8_t>(height));
    return cell;
}

std::optional<Cell> ray_to_cell(const Ray& ray, const Terrain& terrain) {
    constexpr float STEP = 0.25f;
    constexpr float MAX_DISTANCE = 300.0f;

    float previous = 0.0f;
    for (float t = STEP; t < MAX_DISTANCE; t += STEP) {
        const glm::vec3 point = ray.at(t);
        if (point.y <= surface_height(terrain, point.x, point.z)) {
            float low = previous;
            float high = t;
            for (int i = 0; i < 16; ++i) {
                const float mid = 0.5f * (low + high);
                const glm::vec3 midPoint = ray.at(mid);
                if (midPoint.y > surface_height(terrain, midPoint.x, midPoint.z)) {
                    low = mid;
                } else {
                    high = mid;
                }
            }
            // Take the far end of the bracket, not its midpoint: that point is
            // the first one *under* the surface, so it sits inside the block the
            // ray is pointing at instead of in the air just in front of it.
            const glm::vec3 hit = ray.at(high);
            return cell_at(hit.x, hit.z);
        }
        previous = t;
    }
    return std::nullopt;
}

} // namespace city
