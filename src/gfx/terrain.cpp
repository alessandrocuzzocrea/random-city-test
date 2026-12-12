#include "gfx/terrain.h"

MeshData makeTerrain(std::uint32_t cells, float cell_size)
{
    MeshData result;

    // just to be safe
    if (cells == 0) {
        return result;
    }

    const std::uint32_t side = cells + 1;

    // reserve some memory before altman comes and steals some
    result.vertices.reserve(
        static_cast<std::size_t>(side) * side
    );
    result.indices.reserve(
        static_cast<std::size_t>(cells) * cells * 6
    );

    // first one vertex per grid point
    for (std::uint32_t z = 0; z < side; ++z) {
        for (std::uint32_t x = 0; x < side; ++x) {
            result.vertices.push_back(Vertex{
                static_cast<float>(x) * cell_size,
                0.0f,
                static_cast<float>(z) * cell_size,
                0.0f, 1.0f, 0.0f,
                0.0f, 0.0f
            });
        }
    }

    // then connect the vertices into two triangles per cell
    for (std::uint32_t z = 0; z < cells; ++z) {
        for (std::uint32_t x = 0; x < cells; ++x) {
            const std::uint32_t v00 = z * side + x;
            const std::uint32_t v10 = v00 + 1;
            const std::uint32_t v01 = v00 + side;
            const std::uint32_t v11 = v01 + 1;

            result.indices.push_back(v00);
            result.indices.push_back(v01);
            result.indices.push_back(v10);

            result.indices.push_back(v10);
            result.indices.push_back(v01);
            result.indices.push_back(v11);
        }
    }

    return result;
}
