#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <SDL3/SDL_gpu.h>

#include "gfx/mesh.h"

class GFX;
struct BuildingPlacement;
struct TerrainCellData;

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

    void updatePollutionOverlay(
        SDL_GPUCommandBuffer* cmd,
        const std::vector<TerrainCellData>& cell_data,
        std::uint64_t pollution_version
    );

    void draw(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const std::vector<BuildingPlacement>& placements,
        const BuildingPlacement* preview,
        std::uint32_t terrain_cells,
        bool show_pollution
    ) const;

private:
    static const float kLineHeight;
    static const float kTileHeight;
    static const float kPollutionHeight;
    static const float kPreviewTileHeight;

    static MeshData buildTerrainMesh(std::uint32_t cells);
    static MeshData buildGridLineMesh(std::uint32_t cells);
    static MeshData buildTileMesh(float red, float green, float blue);
    static MeshData buildPollutionMesh(std::uint32_t cells);

    SDL_GPUDevice* gpu = nullptr;
    std::uint32_t cells = 0;
    Mesh plane;
    Mesh grid;
    Mesh tile;
    Mesh tile_green;
    Mesh tile_red;
    Mesh pollution_quad;
    SDL_GPUGraphicsPipeline* plane_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* grid_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* tile_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* pollution_pipeline = nullptr;
    SDL_GPUTexture* pollution_texture = nullptr;
    SDL_GPUSampler* pollution_sampler = nullptr;
    SDL_GPUTransferBuffer* pollution_transfer = nullptr;
    std::uint64_t uploaded_pollution_version = 0;
    bool has_uploaded_pollution = false;
};
