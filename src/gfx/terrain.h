#pragma once

#include <cstdint>

#include <SDL3/SDL_gpu.h>

#include "gfx/mesh.h"

class GFX;

class Terrain {
public:
    static const float kCellSize;

    Terrain(
        GFX& gfx,
        std::uint32_t cells,
        SDL_GPUTextureFormat color_format,
        SDL_GPUTextureFormat depth_format
    );
    ~Terrain();

    Terrain(const Terrain&) = delete;
    Terrain& operator=(const Terrain&) = delete;
    Terrain(Terrain&&) = delete;
    Terrain& operator=(Terrain&&) = delete;

    bool valid() const;

    void draw(SDL_GPURenderPass* pass) const;

private:
    static const float kLineHeight;

    static MeshData buildTerrainMesh(std::uint32_t cells);
    static MeshData buildGridLineMesh(std::uint32_t cells);

    SDL_GPUDevice* gpu = nullptr;
    Mesh plane;
    Mesh grid;
    SDL_GPUGraphicsPipeline* plane_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* grid_pipeline = nullptr;
};
