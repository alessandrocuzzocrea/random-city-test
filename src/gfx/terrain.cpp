#include "gfx/terrain.h"

#include <cstddef>

#include "gfx/gfx.h"
#include "gfx/vertex.h"

MeshData Terrain::buildTerrainMesh(
    std::uint32_t cells,
    float cell_size
)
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

MeshData Terrain::buildGridLineMesh(
    std::uint32_t cells,
    float cell_size,
    float height
)
{
    MeshData result;

    if (cells == 0) {
        return result;
    }

    const std::uint32_t side = cells + 1;

    const float size = static_cast<float>(cells) * cell_size;

    const std::size_t vertex_count =
        static_cast<std::size_t>(side) * 4;

    result.vertices.reserve(vertex_count);
    result.indices.reserve(vertex_count);

    for (std::uint32_t z = 0; z < side; ++z) {
        const float offset = static_cast<float>(z) * cell_size;

        const std::uint32_t first =
            static_cast<std::uint32_t>(result.vertices.size());

        result.vertices.push_back(Vertex{
            0.0f, height, offset,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });
        result.vertices.push_back(Vertex{
            size, height, offset,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });

        result.indices.push_back(first);
        result.indices.push_back(first + 1);
    }

    for (std::uint32_t x = 0; x < side; ++x) {
        const float offset = static_cast<float>(x) * cell_size;

        const std::uint32_t first =
            static_cast<std::uint32_t>(result.vertices.size());

        result.vertices.push_back(Vertex{
            offset, height, 0.0f,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });
        result.vertices.push_back(Vertex{
            offset, height, size,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f
        });

        result.indices.push_back(first);
        result.indices.push_back(first + 1);
    }

    return result;
}

void Terrain::bindMesh(
    SDL_GPURenderPass* pass,
    const Mesh& mesh
)
{
    SDL_GPUBufferBinding vertex_binding{};
    vertex_binding.buffer = mesh.vertexBuffer();
    vertex_binding.offset = 0;

    SDL_BindGPUVertexBuffers(
        pass,
        0,
        &vertex_binding,
        1
    );

    SDL_GPUBufferBinding index_binding{};
    index_binding.buffer = mesh.indexBuffer();
    index_binding.offset = 0;

    SDL_BindGPUIndexBuffer(
        pass,
        &index_binding,
        SDL_GPU_INDEXELEMENTSIZE_32BIT
    );
}

SDL_GPUGraphicsPipeline* Terrain::createPipeline(
    GFX& gfx,
    const char* fragment_path,
    SDL_GPUPrimitiveType primitive_type,
    SDL_GPUCullMode cull_mode,
    bool depth_write,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format
)
{
    SDL_GPUShader* vertex_shader = gfx.load_shader(
        "shaders/triangle.vert.spv",
        SDL_GPU_SHADERSTAGE_VERTEX,
        1
    );

    SDL_GPUShader* fragment_shader = gfx.load_shader(
        fragment_path,
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0
    );

    if (!vertex_shader || !fragment_shader) {
        if (vertex_shader) {
            SDL_ReleaseGPUShader(gfx.device(), vertex_shader);
        }
        if (fragment_shader) {
            SDL_ReleaseGPUShader(gfx.device(), fragment_shader);
        }
        return nullptr;
    }

    SDL_GPUColorTargetDescription color_target{};
    color_target.format = color_format;

    SDL_GPUVertexBufferDescription vertex_buffer_description{};
    vertex_buffer_description.slot = 0;
    vertex_buffer_description.pitch = sizeof(Vertex);
    vertex_buffer_description.input_rate =
        SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attributes[3]{};

    attributes[0].location = 0;
    attributes[0].buffer_slot = 0;
    attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[0].offset = offsetof(Vertex, x);

    attributes[1].location = 1;
    attributes[1].buffer_slot = 0;
    attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[1].offset = offsetof(Vertex, nx);

    attributes[2].location = 2;
    attributes[2].buffer_slot = 0;
    attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attributes[2].offset = offsetof(Vertex, u);

    SDL_GPUGraphicsPipelineCreateInfo info{};

    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;

    info.primitive_type = primitive_type;

    info.vertex_input_state.vertex_buffer_descriptions =
        &vertex_buffer_description;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes = 3;

    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = cull_mode;
    info.rasterizer_state.front_face =
        SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;

    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;

    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = depth_write;

    info.target_info.color_target_descriptions = &color_target;
    info.target_info.num_color_targets = 1;
    info.target_info.depth_stencil_format = depth_format;
    info.target_info.has_depth_stencil_target = true;

    SDL_GPUGraphicsPipeline* pipeline =
        SDL_CreateGPUGraphicsPipeline(gfx.device(), &info);

    SDL_ReleaseGPUShader(gfx.device(), vertex_shader);
    SDL_ReleaseGPUShader(gfx.device(), fragment_shader);

    return pipeline;
}

Terrain::Terrain(
    GFX& gfx,
    std::uint32_t cells,
    float cell_size,
    float line_height,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format
)
    : gpu(gfx.device()),
      plane(gfx, buildTerrainMesh(cells, cell_size)),
      grid(gfx, buildGridLineMesh(cells, cell_size, line_height))
{
    if (!gpu || !plane.valid() || !grid.valid()) {
        return;
    }

    plane_pipeline = createPipeline(
        gfx,
        "shaders/terrain.frag.spv",
        SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        SDL_GPU_CULLMODE_BACK,
        true,
        color_format,
        depth_format
    );

    grid_pipeline = createPipeline(
        gfx,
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
