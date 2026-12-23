#include "gfx/streets.h"

#include <algorithm>
#include <cmath>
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

    for (int frame = 0; frame < 16; ++frame) {
        const int frame_column = frame % 4;
        const int frame_row = frame / 4;
        const float frame_x = static_cast<float>(frame_column * 64);
        const float frame_y = static_cast<float>(frame_row * 64);
        const float u0 = (frame_x + 0.5f) / 256.0f;
        const float u1 = (frame_x + 63.5f) / 256.0f;
        const float v0 = (frame_y + 0.5f) / 256.0f;
        const float v1 = (frame_y + 63.5f) / 256.0f;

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
        false,
        color_format,
        depth_format,
        true,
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
    constexpr Uint32 kFrameSize = 64;
    constexpr Uint32 kAtlasBytes = kAtlasWidth * kAtlasHeight * 4;

    constexpr float kRoadHalfWidth = 0.22f;
    constexpr float kCurbWidth = 0.03f;
    constexpr float kPlazaRadius = 0.30f;
    constexpr float kCornerArcRadius = 0.50f;

    std::vector<Uint8> pixels(kAtlasBytes, 0);

    const auto rect_sdf = [](float px, float py,
                             float cx, float cy,
                             float hx, float hy) {
        const float qx = std::fabs(px - cx) - hx;
        const float qy = std::fabs(py - cy) - hy;
        const float outside_x = std::max(qx, 0.0f);
        const float outside_y = std::max(qy, 0.0f);
        const float outside = std::sqrt(
            outside_x * outside_x + outside_y * outside_y);
        const float inside = std::min(std::max(qx, qy), 0.0f);
        return outside + inside;
    };

    const auto circle_sdf = [](float px, float py,
                               float cx, float cy,
                               float radius) {
        const float dx = px - cx;
        const float dy = py - cy;
        return std::sqrt(dx * dx + dy * dy) - radius;
    };

    for (Uint32 mask = 0; mask < 16; ++mask) {
        const Uint32 frame_x = (mask % 4) * kFrameSize;
        const Uint32 frame_y = (mask / 4) * kFrameSize;

        for (Uint32 py = 0; py < kFrameSize; ++py) {
            for (Uint32 px = 0; px < kFrameSize; ++px) {
                const float x =
                    (static_cast<float>(px) + 0.5f)
                    / static_cast<float>(kFrameSize);
                const float y =
                    (static_cast<float>(py) + 0.5f)
                    / static_cast<float>(kFrameSize);

                float sdf = 1.0f;

                if (mask == 0) {
                    sdf = circle_sdf(x, y, 0.5f, 0.5f, kPlazaRadius);
                } else if (mask == 1) {
                    sdf = std::min(
                        rect_sdf(x, y, 0.5f, 0.25f,
                                 kRoadHalfWidth, 0.25f),
                        circle_sdf(x, y, 0.5f, 0.5f,
                                   kRoadHalfWidth)
                    );
                } else if (mask == 2) {
                    sdf = std::min(
                        rect_sdf(x, y, 0.75f, 0.5f,
                                 0.25f, kRoadHalfWidth),
                        circle_sdf(x, y, 0.5f, 0.5f,
                                   kRoadHalfWidth)
                    );
                } else if (mask == 4) {
                    sdf = std::min(
                        rect_sdf(x, y, 0.5f, 0.75f,
                                 kRoadHalfWidth, 0.25f),
                        circle_sdf(x, y, 0.5f, 0.5f,
                                   kRoadHalfWidth)
                    );
                } else if (mask == 8) {
                    sdf = std::min(
                        rect_sdf(x, y, 0.25f, 0.5f,
                                 0.25f, kRoadHalfWidth),
                        circle_sdf(x, y, 0.5f, 0.5f,
                                   kRoadHalfWidth)
                    );
                } else if (mask == 5) {
                    sdf = rect_sdf(x, y, 0.5f, 0.5f,
                                   kRoadHalfWidth, 0.5f);
                } else if (mask == 10) {
                    sdf = rect_sdf(x, y, 0.5f, 0.5f,
                                   0.5f, kRoadHalfWidth);
                } else if (mask == 3 || mask == 6 ||
                           mask == 12 || mask == 9) {
                    float corner_x = 0.0f;
                    float corner_y = 0.0f;

                    if (mask == 3) {
                        corner_x = 1.0f;
                        corner_y = 0.0f;
                    } else if (mask == 6) {
                        corner_x = 1.0f;
                        corner_y = 1.0f;
                    } else if (mask == 12) {
                        corner_x = 0.0f;
                        corner_y = 1.0f;
                    }

                    const float dx = x - corner_x;
                    const float dy = y - corner_y;
                    sdf = std::fabs(
                        std::sqrt(dx * dx + dy * dy)
                        - kCornerArcRadius
                    ) - kRoadHalfWidth;
                } else {
                    if ((mask & 1) != 0) {
                        sdf = std::min(
                            sdf,
                            rect_sdf(x, y, 0.5f, 0.25f,
                                     kRoadHalfWidth, 0.25f)
                        );
                    }
                    if ((mask & 2) != 0) {
                        sdf = std::min(
                            sdf,
                            rect_sdf(x, y, 0.75f, 0.5f,
                                     0.25f, kRoadHalfWidth)
                        );
                    }
                    if ((mask & 4) != 0) {
                        sdf = std::min(
                            sdf,
                            rect_sdf(x, y, 0.5f, 0.75f,
                                     kRoadHalfWidth, 0.25f)
                        );
                    }
                    if ((mask & 8) != 0) {
                        sdf = std::min(
                            sdf,
                            rect_sdf(x, y, 0.25f, 0.5f,
                                     0.25f, kRoadHalfWidth)
                        );
                    }
                }

                if (sdf > 0.0f) {
                    continue;
                }

                const Uint32 index =
                    ((frame_y + py) * kAtlasWidth + frame_x + px) * 4;

                if (sdf <= -kCurbWidth) {
                    pixels[index] = 92;
                    pixels[index + 1] = 90;
                    pixels[index + 2] = 96;
                    pixels[index + 3] = 255;
                } else {
                    pixels[index] = 188;
                    pixels[index + 1] = 184;
                    pixels[index + 2] = 172;
                    pixels[index + 3] = 255;
                }
            }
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
