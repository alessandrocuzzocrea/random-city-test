#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>
#include <SDL3/SDL_gpu.h>

#include "game/game_state.h"
#include "gfx/mesh.h"

class EventBus;
class GFX;

class Agents {
public:
    Agents(
        GFX& gfx,
        SDL_GPUTextureFormat color_format,
        SDL_GPUTextureFormat depth_format
    );
    ~Agents();

    Agents(const Agents&) = delete;
    Agents& operator=(const Agents&) = delete;
    Agents(Agents&&) = delete;
    Agents& operator=(Agents&&) = delete;

    bool valid() const;

    bool load(EventBus& event_bus);

    void draw(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const std::vector<Agent>& agents,
        std::uint32_t terrain_cells
    ) const;

private:
    void drawAgent(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const Agent& agent,
        std::uint32_t terrain_cells
    ) const;

    GFX& gfx;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    std::vector<Mesh> models;   // indexed by static_cast<std::size_t>(AgentKind)
};
