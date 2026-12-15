#include "gfx/terrain.h"

#include <cstddef>

#include "game/grid.h"
#include "gfx/gfx.h"
#include "gfx/render_pipeline.h"
#include "gfx/vertex.h"

const float Terrain::kLineHeight = 0.01f;

MeshData Terrain::buildTerrainMesh(std::uint32_t cells)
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
    const std::int64_t first_cell = min_cell_index(cells);

    for (std::uint32_t z = 0; z < side; ++z) {
        for (std::uint32_t x = 0; x < side; ++x) {
            const glm::vec3 world = cell_position_to_world(
                static_cast<float>(first_cell) + static_cast<float>(x),
                static_cast<float>(first_cell) + static_cast<float>(z),
                cells
            );

            result.vertices.push_back(Vertex{
                world.x,
                0.0f,
                world.z,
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

MeshData Terrain::buildGridLineMesh(std::uint32_t cells)
{
    MeshData result;

    if (cells == 0) {
        return result;
    }

    const std::uint32_t side = cells + 1;

    const float first_cell = static_cast<float>(min_cell_index(cells));
    const float last_cell = static_cast<float>(end_cell_index(cells));

    const float start = cell_position_to_world(
        first_cell, first_cell, cells).x;
    const float end = cell_position_to_world(
        last_cell, last_cell, cells).x;

    const std::size_t vertex_count =
        static_cast<std::size_t>(side) * 4;

    result.vertices.reserve(vertex_count);
    result.indices.reserve(vertex_count);

    for (std::uint32_t z = 0; z < side; ++z) {
        const float z_world = cell_position_to_world(
            first_cell,
            first_cell + static_cast<float>(z),
            cells
        ).z;

        const std::uint32_t first =
            static_cast<std::uint32_t>(result.vertices.size());

        result.vertices.push_back(Vertex{
            start, kLineHeight, z_world,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });
        result.vertices.push_back(Vertex{
            end, kLineHeight, z_world,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });

        result.indices.push_back(first);
        result.indices.push_back(first + 1);
    }

    for (std::uint32_t x = 0; x < side; ++x) {
        const float x_world = cell_position_to_world(
            first_cell + static_cast<float>(x),
            first_cell,
            cells
        ).x;

        const std::uint32_t first =
            static_cast<std::uint32_t>(result.vertices.size());

        result.vertices.push_back(Vertex{
            x_world, kLineHeight, start,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });
        result.vertices.push_back(Vertex{
            x_world, kLineHeight, end,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });

        result.indices.push_back(first);
        result.indices.push_back(first + 1);
    }

    return result;
}

Terrain::Terrain(
    GFX& gfx,
    std::uint32_t cells,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format
)
    : gpu(gfx.device()),
      plane(gfx, buildTerrainMesh(cells)),
      grid(gfx, buildGridLineMesh(cells))
{
    if (!gpu || !plane.valid() || !grid.valid()) {
        return;
    }

    plane_pipeline = createRenderPipeline(
        gfx,
        "shaders/mesh.vert.spv",
        "shaders/terrain.frag.spv",
        SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        SDL_GPU_CULLMODE_BACK,
        true,
        color_format,
        depth_format
    );

    grid_pipeline = createRenderPipeline(
        gfx,
        "shaders/mesh.vert.spv",
        "shaders/grid.frag.spv",
        SDL_GPU_PRIMITIVETYPE_LINELIST,
        SDL_GPU_CULLMODE_NONE,
        false,
        color_format,
        depth_format
    );
}

Terrain::~Terrain()
{
    if (plane_pipeline) {
        SDL_ReleaseGPUGraphicsPipeline(gpu, plane_pipeline);
        plane_pipeline = nullptr;
    }

    if (grid_pipeline) {
        SDL_ReleaseGPUGraphicsPipeline(gpu, grid_pipeline);
        grid_pipeline = nullptr;
    }
}

bool Terrain::valid() const
{
    return gpu
        && plane.valid()
        && grid.valid()
        && plane_pipeline
        && grid_pipeline;
}

void Terrain::draw(SDL_GPURenderPass* pass) const
{
    if (!valid()) {
        return;
    }

    SDL_BindGPUGraphicsPipeline(pass, plane_pipeline);
    bindMesh(pass, plane);
    SDL_DrawGPUIndexedPrimitives(
        pass,
        plane.indexCount(),
        1,
        0,
        0,
        0
    );

    SDL_BindGPUGraphicsPipeline(pass, grid_pipeline);
    bindMesh(pass, grid);
    SDL_DrawGPUIndexedPrimitives(
        pass,
        grid.indexCount(),
        1,
        0,
        0,
        0
    );
}
