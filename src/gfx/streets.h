#pragma once

#include <cstdint>
#include <set>
#include <utility>

#include <glm/glm.hpp>
#include <SDL3/SDL_gpu.h>

#include "gfx/mesh.h"

class GFX;

class Streets {
public:
    Streets(
        GFX& gfx,
        SDL_GPUTextureFormat color_format,
        SDL_GPUTextureFormat depth_format
    );
    ~Streets();

    Streets(const Streets&) = delete;
    Streets& operator=(const Streets&) = delete;
    Streets(Streets&&) = delete;
    Streets& operator=(Streets&&) = delete;

    bool valid() const;

    void draw(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const std::set<std::pair<std::uint32_t, std::uint32_t>>& cells,
        std::uint32_t terrain_cells
    ) const;

private:
    static MeshData buildTileMesh();
    bool loadTexture();

    SDL_GPUDevice* gpu = nullptr;
    Mesh tile_mesh;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    SDL_GPUTexture* texture = nullptr;
    SDL_GPUSampler* sampler = nullptr;
};
