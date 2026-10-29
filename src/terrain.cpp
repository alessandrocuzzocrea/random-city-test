#include "terrain.h"

#include <algorithm>
#include <cmath>

namespace city {

float hash01(int x, int y) {
    // `wrapping_mul` on the Rust side is plain unsigned overflow here, which C++
    // defines for unsigned types.
    uint32_t h = static_cast<uint32_t>(x) * 374761393u ^ static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0x00ffffffu) / static_cast<float>(0x00ffffffu);
}

float value_noise(float x, float y) {
    const float xi = std::floor(x);
    const float yi = std::floor(y);
    const float fx = x - xi;
    const float fy = y - yi;
    // Smoothstep: 0 at the lattice point, 1 at the next one, flat at both ends.
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);
    const int x0 = static_cast<int>(xi);
    const int y0 = static_cast<int>(yi);

    const float top = hash01(x0, y0) + (hash01(x0 + 1, y0) - hash01(x0, y0)) * sx;
    const float bottom = hash01(x0, y0 + 1) + (hash01(x0 + 1, y0 + 1) - hash01(x0, y0 + 1)) * sx;
    return top + (bottom - top) * sy;
}

Terrain Terrain::generate() {
    Terrain terrain;
    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            // Two octaves: one broad shape, one finer detail. The divisors scale
            // cell coordinates down, so a feature spans several cells.
            const float broad = value_noise(static_cast<float>(x) / 9.0f, static_cast<float>(y) / 9.0f);
            const float detail = value_noise(static_cast<float>(x) / 3.5f, static_cast<float>(y) / 3.5f);
            const float n = broad + detail * 0.45f;
            // Squeeze 0..1.45 into three levels. These two numbers are the "style
            // dial": picked by measuring the histogram, landing on roughly a quarter
            // low, half mid, a quarter high.
            const int level = static_cast<int>(std::lroundf((n - 0.68f) * 3.2f));
            terrain.set(x, y, static_cast<int8_t>(std::clamp(level, MIN_LEVEL, MAX_LEVEL)));
        }
    }
    return terrain;
}

float corner_height(const Terrain& terrain, int cx, int cy) {
    int lowest = 0;
    int highest = 0;
    bool found = false;
    for (int dy = -1; dy <= 0; ++dy) {
        for (int dx = -1; dx <= 0; ++dx) {
            const int x = cx + dx;
            const int y = cy + dy;
            if (x < 0 || x >= GRID || y < 0 || y >= GRID) {
                continue;
            }
            const int height = terrain.at(x, y);
            // Both extremes, so the corner can sit between them instead of always
            // hugging the low one.
            if (!found) {
                lowest = height;
                highest = height;
                found = true;
            } else {
                lowest = std::min(lowest, height);
                highest = std::max(highest, height);
            }
        }
    }
    return static_cast<float>(lowest + highest) * (0.5f * LEVEL);
}

std::vector<float> corner_heights(const Terrain& terrain) {
    const int n = GRID + 1;
    std::vector<float> corners(static_cast<size_t>(n) * n, 0.0f);
    for (int cy = 0; cy < n; ++cy) {
        for (int cx = 0; cx < n; ++cx) {
            corners[static_cast<size_t>(cy) * n + cx] = corner_height(terrain, cx, cy);
        }
    }
    return corners;
}

XZ corner_world(int cx, int cy) {
    const float half = static_cast<float>(GRID) / 2.0f;
    return {(static_cast<float>(cx) - half) * CELL, (static_cast<float>(cy) - half) * CELL};
}

Rgb ground_color(int level) {
    if (level <= -1) {
        return {0.42f, 0.44f, 0.30f};
    }
    if (level == 0) {
        return {0.30f, 0.45f, 0.24f};
    }
    return {0.58f, 0.58f, 0.32f};
}

} // namespace city
