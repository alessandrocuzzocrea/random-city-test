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

float surface_height(const std::vector<float>& corners, float x, float z) {
    const int n = GRID + 1;
    const float half = static_cast<float>(GRID) / 2.0f;

    const float gx = x / CELL + half;
    const float gz = z / CELL + half;
    if (gx < 0.0f || gz < 0.0f || gx >= static_cast<float>(GRID) || gz >= static_cast<float>(GRID)) {
        // Off the map there is no surface to hit. Returning the edge height here
        // instead would make rays that pass beside the map "hit" its rim.
        return -std::numeric_limits<float>::infinity();
    }
    const int ix = static_cast<int>(gx);
    const int iz = static_cast<int>(gz);
    const float fx = gx - static_cast<float>(ix);
    const float fz = gz - static_cast<float>(iz);

    const float h00 = corners[static_cast<size_t>(iz) * n + ix];
    const float h10 = corners[static_cast<size_t>(iz) * n + ix + 1];
    const float h01 = corners[static_cast<size_t>(iz + 1) * n + ix];
    const float h11 = corners[static_cast<size_t>(iz + 1) * n + ix + 1];

    if (fx + fz <= 1.0f) {
        // Near triangle: interpolate outwards from the (0, 0) corner.
        return h00 + fx * (h10 - h00) + fz * (h01 - h00);
    }
    // Far triangle: interpolate outwards from the (1, 1) corner.
    return h11 + (1.0f - fx) * (h01 - h11) + (1.0f - fz) * (h10 - h11);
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
    const std::vector<float> corners = corner_heights(terrain);

    float previous = 0.0f;
    for (float t = STEP; t < MAX_DISTANCE; t += STEP) {
        const glm::vec3 point = ray.at(t);
        if (point.y <= surface_height(corners, point.x, point.z)) {
            float low = previous;
            float high = t;
            for (int i = 0; i < 16; ++i) {
                const float mid = 0.5f * (low + high);
                const glm::vec3 midPoint = ray.at(mid);
                if (midPoint.y > surface_height(corners, midPoint.x, midPoint.z)) {
                    low = mid;
                } else {
                    high = mid;
                }
            }
            const glm::vec3 hit = ray.at(0.5f * (low + high));
            return cell_at(hit.x, hit.z);
        }
        previous = t;
    }
    return std::nullopt;
}

} // namespace city
