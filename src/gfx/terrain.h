#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <SDL3/SDL_gpu.h>

#include "gfx/mesh.h"

class GFX;
struct BuildingPlacement;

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

    void draw(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const std::vector<BuildingPlacement>& placements,
        const BuildingPlacement* preview,
        std::uint32_t terrain_cells
    ) const;

private:
    static const float kLineHeight;
    static const float kTileHeight;
    static const float kPreviewTileHeight;

    static MeshData buildTerrainMesh(std::uint32_t cells);
    static MeshData buildGridLineMesh(std::uint32_t cells);
    static MeshData buildTileMesh(float red, float green, float blue);

    SDL_GPUDevice* gpu = nullptr;
    Mesh plane;
    Mesh grid;
    Mesh tile;
    Mesh tile_green;
    Mesh tile_red;
    SDL_GPUGraphicsPipeline* plane_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* grid_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* tile_pipeline = nullptr;
};
