#pragma once

#include <cstdint>

#include <SDL3/SDL_gpu.h>

#include "gfx/mesh.h"

class GFX;

class Terrain {
public:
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
    static constexpr float kCellSize = 1.0f;
    static constexpr float kLineHeight = 0.01f;

    static MeshData buildTerrainMesh(std::uint32_t cells);
    static MeshData buildGridLineMesh(std::uint32_t cells);
    static void bindMesh(
        SDL_GPURenderPass* pass,
        const Mesh& mesh
    );
    static SDL_GPUGraphicsPipeline* createPipeline(
        GFX& gfx,
        const char* fragment_path,
        SDL_GPUPrimitiveType primitive_type,
        SDL_GPUCullMode cull_mode,
        bool depth_write,
        SDL_GPUTextureFormat color_format,
        SDL_GPUTextureFormat depth_format
    );

    SDL_GPUDevice* gpu = nullptr;
    Mesh plane;
    Mesh grid;
    SDL_GPUGraphicsPipeline* plane_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* grid_pipeline = nullptr;
};
