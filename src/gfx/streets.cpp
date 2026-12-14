#include "gfx/streets.h"

#include <cstring>
#include <iostream>
#include <limits>

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>

#include "game/game_state.h"
#include "game/grid.h"
#include "gfx/gfx.h"
#include "gfx/render_pipeline.h"
#include "gfx/scene_uniform.h"
#include "gfx/vertex.h"

static bool has_street_cell(
    const std::set<std::pair<std::uint32_t, std::uint32_t>>& cells,
    std::int64_t cell_x,
    std::int64_t cell_z
)
{
    if (cell_x < 0 || cell_z < 0) {
        return false;
    }

    const std::int64_t max_cell =
        static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());

    if (cell_x > max_cell || cell_z > max_cell) {
        return false;
    }

    return cells.count({
        static_cast<std::uint32_t>(cell_x),
        static_cast<std::uint32_t>(cell_z)
    }) != 0;
}

MeshData Streets::buildTileMesh()
{
    MeshData result;

    const float v0 = 0.5f / 16.0f;
    const float v1 = 15.5f / 16.0f;

    for (int frame = 0; frame < 3; ++frame) {
        const float u0 = (static_cast<float>(frame) * 16.0f + 0.5f) / 48.0f;
        const float u1 =
            (static_cast<float>(frame + 1) * 16.0f - 0.5f) / 48.0f;

        const std::uint32_t base =
            static_cast<std::uint32_t>(result.vertices.size());

        result.vertices.push_back(Vertex{
            0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
            u0, v0
        });
        result.vertices.push_back(Vertex{
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
            u1, v0
        });
        result.vertices.push_back(Vertex{
            0.0f, 0.0f, 1.0f,
            0.0f, 1.0f, 0.0f,
            u0, v1
        });
        result.vertices.push_back(Vertex{
            1.0f, 0.0f, 1.0f,
            0.0f, 1.0f, 0.0f,
            u1, v1
        });

        result.indices.push_back(base);
        result.indices.push_back(base + 2);
        result.indices.push_back(base + 1);

        result.indices.push_back(base + 1);
        result.indices.push_back(base + 2);
        result.indices.push_back(base + 3);
    }

    return result;
}

Streets::Streets(
    GFX& gfx,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format
)
    : gpu(gfx.device()),
      tile_mesh(gfx, buildTileMesh())
{
    if (!gpu || !tile_mesh.valid()) {
        return;
    }

    pipeline = createRenderPipeline(
        gfx,
        "shaders/street.vert.spv",
        "shaders/street.frag.spv",
        SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        SDL_GPU_CULLMODE_BACK,
        true,
        color_format,
        depth_format,
        false,
        1
    );

    if (!pipeline) {
        return;
    }

    if (!loadTexture()) {
        return;
    }

    SDL_GPUSamplerCreateInfo sampler_info{};
    sampler_info.min_filter = SDL_GPU_FILTER_NEAREST;
    sampler_info.mag_filter = SDL_GPU_FILTER_NEAREST;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;

    sampler = SDL_CreateGPUSampler(gpu, &sampler_info);

    if (!sampler) {
        std::cerr << "Street sampler creation failed: "
                  << SDL_GetError() << '\n';
    }
}

Streets::~Streets()
{
    if (pipeline) {
        SDL_ReleaseGPUGraphicsPipeline(gpu, pipeline);
        pipeline = nullptr;
    }

    if (texture) {
        SDL_ReleaseGPUTexture(gpu, texture);
        texture = nullptr;
    }

    if (sampler) {
        SDL_ReleaseGPUSampler(gpu, sampler);
        sampler = nullptr;
    }
}

bool Streets::valid() const
{
    return gpu
        && tile_mesh.valid()
        && pipeline
        && texture
        && sampler;
}

bool Streets::loadTexture()
{
    const char* path = "data/base/tex/street-sheet.png";

    SDL_Surface* surface = SDL_LoadPNG(path);

    if (!surface) {
        std::cerr << "Failed to load street sheet " << path << ": "
                  << SDL_GetError() << '\n';
        return false;
    }

    SDL_Surface* converted =
        SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surface);

    if (!converted) {
        std::cerr << "Failed to convert street sheet " << path << ": "
                  << SDL_GetError() << '\n';
        return false;
    }

    if (converted->w != 48 || converted->h != 16) {
        std::cerr << "Street sheet " << path
                  << " must be 48x16 pixels\n";
        SDL_DestroySurface(converted);
        return false;
    }

    SDL_GPUTextureCreateInfo texture_info{};
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture_info.width = 48;
    texture_info.height = 16;
    texture_info.layer_count_or_depth = 1;
    texture_info.num_levels = 1;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;

    texture = SDL_CreateGPUTexture(gpu, &texture_info);

    if (!texture) {
        std::cerr << "Street texture creation failed for " << path << ": "
                  << SDL_GetError() << '\n';
        SDL_DestroySurface(converted);
        return false;
    }

    const Uint32 row_bytes = 48 * 4;
    const Uint32 texture_bytes = row_bytes * 16;

    SDL_GPUTransferBufferCreateInfo transfer_info{};
    transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transfer_info.size = texture_bytes;

    SDL_GPUTransferBuffer* transfer =
        SDL_CreateGPUTransferBuffer(gpu, &transfer_info);

    if (!transfer) {
        std::cerr << "Street transfer buffer creation failed: "
                  << SDL_GetError() << '\n';
        SDL_DestroySurface(converted);
        SDL_ReleaseGPUTexture(gpu, texture);
        texture = nullptr;
        return false;
    }

    void* mapped = SDL_MapGPUTransferBuffer(gpu, transfer, false);

    if (!mapped) {
        std::cerr << "Street transfer buffer mapping failed: "
                  << SDL_GetError() << '\n';
        SDL_ReleaseGPUTransferBuffer(gpu, transfer);
        SDL_DestroySurface(converted);
        SDL_ReleaseGPUTexture(gpu, texture);
        texture = nullptr;
        return false;
    }

    const Uint8* source_pixels =
        static_cast<const Uint8*>(converted->pixels);
    Uint8* destination_pixels = static_cast<Uint8*>(mapped);
    const Uint32 source_pitch = static_cast<Uint32>(converted->pitch);

    for (Uint32 row = 0; row < 16; ++row) {
        std::memcpy(
            destination_pixels + row * row_bytes,
            source_pixels + row * source_pitch,
            row_bytes
        );
    }

    SDL_UnmapGPUTransferBuffer(gpu, transfer);
    SDL_DestroySurface(converted);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu);

    if (!cmd) {
        std::cerr << "Street upload command buffer failed: "
                  << SDL_GetError() << '\n';
        SDL_ReleaseGPUTransferBuffer(gpu, transfer);
        SDL_ReleaseGPUTexture(gpu, texture);
        texture = nullptr;
        return false;
    }

    SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(cmd);

    SDL_GPUTextureTransferInfo source{};
    source.transfer_buffer = transfer;
    source.offset = 0;
    source.pixels_per_row = 48;
    source.rows_per_layer = 16;

    SDL_GPUTextureRegion destination{};
    destination.texture = texture;
    destination.w = 48;
    destination.h = 16;
    destination.d = 1;

    SDL_UploadToGPUTexture(copy_pass, &source, &destination, false);
    SDL_EndGPUCopyPass(copy_pass);

    if (!SDL_SubmitGPUCommandBuffer(cmd)) {
        std::cerr << "Street upload submit failed: "
                  << SDL_GetError() << '\n';
        SDL_ReleaseGPUTransferBuffer(gpu, transfer);
        SDL_ReleaseGPUTexture(gpu, texture);
        texture = nullptr;
        return false;
    }

    SDL_WaitForGPUIdle(gpu);
    SDL_ReleaseGPUTransferBuffer(gpu, transfer);

    return true;
}

void Streets::draw(
    SDL_GPUCommandBuffer* cmd,
    SDL_GPURenderPass* pass,
    const glm::mat4& view_projection,
    const std::set<std::pair<std::uint32_t, std::uint32_t>>& cells,
    std::uint32_t terrain_cells
) const
{
    if (!valid() || cells.empty()) {
        return;
    }

    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    bindMesh(pass, tile_mesh);

    SDL_GPUTextureSamplerBinding texture_binding{};
    texture_binding.texture = texture;
    texture_binding.sampler = sampler;
    SDL_BindGPUFragmentSamplers(pass, 0, &texture_binding, 1);

    for (const std::pair<std::uint32_t, std::uint32_t>& cell : cells) {
        const std::int64_t cell_x = static_cast<std::int64_t>(cell.first);
        const std::int64_t cell_z = static_cast<std::int64_t>(cell.second);

        const bool north = has_street_cell(cells, cell_x, cell_z - 1);
        const bool east = has_street_cell(cells, cell_x + 1, cell_z);
        const bool south = has_street_cell(cells, cell_x, cell_z + 1);
        const bool west = has_street_cell(cells, cell_x - 1, cell_z);

        const StreetTile tile =
            choose_street_tile(north, east, south, west);

        const glm::vec3 world = cell_position_to_world(
            static_cast<float>(cell.first),
            static_cast<float>(cell.second),
            terrain_cells
        );

        SceneUniform scene_uniform = {};
        scene_uniform.view_projection = view_projection;
        scene_uniform.model = glm::translate(
            glm::mat4(1.0f),
            glm::vec3(world.x, 0.005f, world.z)
        );

        SDL_PushGPUVertexUniformData(
            cmd, 0, &scene_uniform, sizeof(scene_uniform)
        );

        SDL_DrawGPUIndexedPrimitives(
            pass,
            6,
            1,
            static_cast<Uint32>(tile) * 6,
            0,
            0
        );
    }
}
