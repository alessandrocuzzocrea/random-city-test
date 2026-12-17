#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <SDL3/SDL_gpu.h>

#include "gfx/mesh.h"
#include "game/game_state.h"

class BuildingDefinitions;
class EventBus;
class GFX;

class Buildings {
public:
    Buildings(
        GFX& gfx,
        SDL_GPUTextureFormat color_format,
        SDL_GPUTextureFormat depth_format
    );
    ~Buildings();

    Buildings(const Buildings&) = delete;
    Buildings& operator=(const Buildings&) = delete;
    Buildings(Buildings&&) = delete;
    Buildings& operator=(Buildings&&) = delete;

    bool valid() const;

    bool load(EventBus& event_bus, const BuildingDefinitions& definitions);

    void draw(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const std::vector<BuildingPlacement>& placements,
        std::uint32_t terrain_cells,
        const BuildingPlacement* preview = nullptr
    ) const;

private:
    void drawPlacement(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const BuildingPlacement& placement,
        std::uint32_t terrain_cells
    ) const;

    struct Model {
        Model(
            Mesh&& mesh,
            const glm::vec3& bounds_min,
            const glm::vec3& bounds_max
        );

        Mesh mesh;
        glm::vec3 bounds_min;
        glm::vec3 bounds_max;
    };

    GFX& gfx;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    SDL_GPUGraphicsPipeline* preview_pipeline = nullptr;

    std::vector<Model> models;

    std::unordered_map<std::string, std::size_t> by_name;
};
