#include "gfx/streets.h"

#include <cstring>
#include <iostream>
#include <vector>

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>

#include "game/game_state.h"
#include "game/grid.h"
#include "gfx/gfx.h"
#include "gfx/render_pipeline.h"
#include "gfx/scene_uniform.h"
#include "gfx/vertex.h"

MeshData Streets::buildTileMesh()
{
    MeshData result;

    for (int frame = 0; frame < 256; ++frame) {
        const int frame_column = frame % 16;
        const int frame_row = frame / 16;
        const float frame_x = static_cast<float>(frame_column * 16);
        const float frame_y = static_cast<float>(frame_row * 16);
        const float u0 = (frame_x + 0.5f) / 256.0f;
        const float u1 = (frame_x + 15.5f) / 256.0f;
        const float v0 = (frame_y + 0.5f) / 256.0f;
        const float v1 = (frame_y + 15.5f) / 256.0f;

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
    constexpr Uint32 kAtlasWidth = 256;
    constexpr Uint32 kAtlasHeight = 256;
    constexpr Uint32 kFrameSize = 16;
    constexpr Uint32 kFramesPerRow = 16;
    constexpr Uint32 kAtlasBytes = kAtlasWidth * kAtlasHeight * 4;

    std::vector<Uint8> pixels(kAtlasBytes);

    for (Uint32 pixel = 0; pixel < kAtlasWidth * kAtlasHeight; ++pixel) {
        const Uint32 index = pixel * 4;
        pixels[index] = 132;
        pixels[index + 1] = 126;
        pixels[index + 2] = 135;
        pixels[index + 3] = 255;
    }

    const auto set_white = [&pixels](Uint32 x, Uint32 y) {
        const Uint32 index = (y * kAtlasWidth + x) * 4;
        pixels[index] = 255;
        pixels[index + 1] = 255;
        pixels[index + 2] = 255;
        pixels[index + 3] = 255;
    };

    const Uint32 north_rows[4] = { 0, 1, 4, 5 };
    const Uint32 south_rows[4] = { 10, 11, 14, 15 };
    const Uint32 centerline_columns[2] = { 7, 8 };
    const Uint32 centerline_rows[2] = { 7, 8 };
    const Uint32 east_columns[4] = { 10, 11, 14, 15 };
    const Uint32 west_columns[4] = { 0, 1, 4, 5 };

    for (Uint32 mask = 0; mask < 256; ++mask) {
        const Uint32 frame_x =
            (mask % kFramesPerRow) * kFrameSize;
        const Uint32 frame_y =
            (mask / kFramesPerRow) * kFrameSize;

        bool north =
            (mask & static_cast<Uint32>(StreetTile::North)) != 0;
        bool east =
            (mask & static_cast<Uint32>(StreetTile::East)) != 0;
        bool south =
            (mask & static_cast<Uint32>(StreetTile::South)) != 0;
        bool west =
            (mask & static_cast<Uint32>(StreetTile::West)) != 0;
        bool north_east =
            (mask & static_cast<Uint32>(StreetTile::NorthEast)) != 0;
        bool south_east =
            (mask & static_cast<Uint32>(StreetTile::SouthEast)) != 0;
        bool south_west =
            (mask & static_cast<Uint32>(StreetTile::SouthWest)) != 0;
        bool north_west =
            (mask & static_cast<Uint32>(StreetTile::NorthWest)) != 0;

        if (mask == 0) {
            east = true;
            west = true;
        } else if (!north_east && !south_east &&
                   !south_west && !north_west)
        {
            if (!east && !west && (north || south)) {
                north = true;
                south = true;
            } else if (!north && !south && (east || west)) {
                east = true;
                west = true;
            }
        } else if (!north && !east && !south && !west) {
            if (!north_west && !south_east &&
                (north_east || south_west))
            {
                north_east = true;
                south_west = true;
            } else if (!north_east && !south_west &&
                       (north_west || south_east))
            {
                north_west = true;
                south_east = true;
            }
        }

        const auto paint_diagonal_arm = [&set_white, frame_x, frame_y](
            int step_x,
            int step_z
        ) {
            const Uint32 start_column = step_x > 0 ? 8 : 7;
            const Uint32 start_row = step_z > 0 ? 8 : 7;
            const Uint32 steps[4] = { 2, 3, 6, 7 };

            for (Uint32 i = 0; i < 4; ++i) {
                const Uint32 column = static_cast<Uint32>(
                    static_cast<int>(start_column)
                    + step_x * static_cast<int>(steps[i]));
                const Uint32 row = static_cast<Uint32>(
                    static_cast<int>(start_row)
                    + step_z * static_cast<int>(steps[i]));
                const Uint32 second_column = static_cast<Uint32>(
                    static_cast<int>(column) - step_x);

                set_white(frame_x + column, frame_y + row);
                set_white(frame_x + second_column, frame_y + row);
            }
        };

        for (Uint32 column = 0; column < 2; ++column) {
            for (Uint32 row = 0; row < 2; ++row) {
                set_white(
                    frame_x + centerline_columns[column],
                    frame_y + centerline_rows[row]
                );
            }
        }

        if (north) {
            for (Uint32 row = 0; row < 4; ++row) {
                for (Uint32 column = 0; column < 2; ++column) {
                    set_white(
                        frame_x + centerline_columns[column],
                        frame_y + north_rows[row]
                    );
                }
            }
        }

        if (south) {
            for (Uint32 row = 0; row < 4; ++row) {
                for (Uint32 column = 0; column < 2; ++column) {
                    set_white(
                        frame_x + centerline_columns[column],
                        frame_y + south_rows[row]
                    );
                }
            }
        }

        if (east) {
            for (Uint32 column = 0; column < 4; ++column) {
                for (Uint32 row = 0; row < 2; ++row) {
                    set_white(
                        frame_x + east_columns[column],
                        frame_y + centerline_rows[row]
                    );
                }
            }
        }

        if (west) {
            for (Uint32 column = 0; column < 4; ++column) {
                for (Uint32 row = 0; row < 2; ++row) {
                    set_white(
                        frame_x + west_columns[column],
                        frame_y + centerline_rows[row]
                    );
                }
            }
        }

        if (north_east) {
            paint_diagonal_arm(1, -1);
        }
        if (south_east) {
            paint_diagonal_arm(1, 1);
        }
        if (south_west) {
            paint_diagonal_arm(-1, 1);
        }
        if (north_west) {
            paint_diagonal_arm(-1, -1);
        }
    }

    SDL_GPUTextureCreateInfo texture_info{};
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture_info.width = kAtlasWidth;
    texture_info.height = kAtlasHeight;
    texture_info.layer_count_or_depth = 1;
    texture_info.num_levels = 1;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;

    texture = SDL_CreateGPUTexture(gpu, &texture_info);

    if (!texture) {
        std::cerr << "Street texture creation failed: "
                  << SDL_GetError() << '\n';
        return false;
    }

    const Uint32 row_bytes = kAtlasWidth * 4;
    const Uint32 texture_bytes = row_bytes * kAtlasHeight;

    SDL_GPUTransferBufferCreateInfo transfer_info{};
    transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transfer_info.size = texture_bytes;

    SDL_GPUTransferBuffer* transfer =
        SDL_CreateGPUTransferBuffer(gpu, &transfer_info);

    if (!transfer) {
        std::cerr << "Street transfer buffer creation failed: "
                  << SDL_GetError() << '\n';
        SDL_ReleaseGPUTexture(gpu, texture);
        texture = nullptr;
        return false;
    }

    void* mapped = SDL_MapGPUTransferBuffer(gpu, transfer, false);

    if (!mapped) {
        std::cerr << "Street transfer buffer mapping failed: "
                  << SDL_GetError() << '\n';
        SDL_ReleaseGPUTransferBuffer(gpu, transfer);
        SDL_ReleaseGPUTexture(gpu, texture);
        texture = nullptr;
        return false;
    }

    std::memcpy(mapped, pixels.data(), texture_bytes);

    SDL_UnmapGPUTransferBuffer(gpu, transfer);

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
    source.pixels_per_row = kAtlasWidth;
    source.rows_per_layer = kAtlasHeight;

    SDL_GPUTextureRegion destination{};
    destination.texture = texture;
    destination.w = kAtlasWidth;
    destination.h = kAtlasHeight;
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
    const GameState& game_state,
    std::uint32_t terrain_cells
) const
{
    const auto& cells = game_state.streetCells();

    if (!valid() || cells.empty()) {
        return;
    }

    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    bindMesh(pass, tile_mesh);

    SDL_GPUTextureSamplerBinding texture_binding{};
    texture_binding.texture = texture;
    texture_binding.sampler = sampler;
    SDL_BindGPUFragmentSamplers(pass, 0, &texture_binding, 1);

    for (const std::pair<std::int64_t, std::int64_t>& cell : cells) {
        const std::int64_t cell_x = cell.first;
        const std::int64_t cell_z = cell.second;

        const StreetTile tile =
            game_state.streetTileAt(cell_x, cell_z);
        const Uint32 mask = static_cast<Uint32>(tile);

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
            mask * 6,
            0,
            0
        );
    }
}
